
#include "../headers/CGIhandler.hpp"

#include <unistd.h>
#include <iostream>
#include <sstream>
#include <cstdlib>
#include <sys/stat.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <cctype>

static const string getHeaderCaseInsensitive(const Request &request, const string &name)
{
    const string &exact = request.getHeader(name);
    if (!exact.empty())
        return exact;

    string lower = name;
    for (size_t i = 0; i < lower.size(); ++i)
        lower[i] = static_cast<char>(tolower(static_cast<unsigned char>(lower[i])));

    return request.getHeader(lower);
}

CGIhandler::CGIhandler() {}

CGIhandler::~CGIhandler() {}

CGIhandler::CGIhandler(const CGIhandler &other) : env(other.env) {}

CGIhandler &CGIhandler::operator=(const CGIhandler &other)
{
	if (this != &other)
		env = other.env;
	return *this;
}

void CGIhandler::buildEnv(const Request &request, const Config &config) {
    env.clear();

    const string &uri = request.getUri();
    size_t queryPos = uri.find('?');
    string scriptName = (queryPos != string::npos) ? uri.substr(0, queryPos) : uri;
    string queryString = (queryPos != string::npos) ? uri.substr(queryPos + 1) : "";
    ostringstream ss;

    env.push_back("REQUEST_METHOD=" + request.getMethod());
    env.push_back("QUERY_STRING=" + queryString);

    string contentLength = getHeaderCaseInsensitive(request, "Content-Length");
    if (contentLength.empty()) {
        ss << request.getBody().size();
        contentLength = ss.str();
    }

    string contentType = getHeaderCaseInsensitive(request, "Content-Type");

    env.push_back("CONTENT_LENGTH=" + contentLength);
    env.push_back("CONTENT_TYPE=" + contentType);
    env.push_back("SCRIPT_NAME=" + scriptName);
    env.push_back("SCRIPT_FILENAME=" + config.getRoot() + scriptName);
    env.push_back("PATH_INFO=" + scriptName);
    env.push_back("SERVER_NAME=" + config.getServerName());
    {
        ostringstream port;
        port << config.getListen();
        env.push_back("SERVER_PORT=" + port.str());
    }
    env.push_back("REMOTE_ADDR=127.0.0.1");
    env.push_back("SERVER_PROTOCOL=" + request.getHttpVersion());
    env.push_back("GATEWAY_INTERFACE=CGI/1.1");
    env.push_back("SERVER_SOFTWARE=webserv/1.0");
}

CGIprocess *CGIhandler::startCGI(const Request &request, const Config &config, int clientFd) {
    buildEnv(request, config);

    const string &uri = request.getUri();
    size_t queryPos = uri.find('?');
    string scriptName = (queryPos != string::npos) ? uri.substr(0, queryPos) : uri;
    string scriptPath = config.getRoot() + scriptName;
    struct stat st;

    if (stat(scriptPath.c_str(), &st) == -1)
        return NULL;

    if (!S_ISREG(st.st_mode))
        return NULL;

    if (access(scriptPath.c_str(), X_OK) == -1)
        return NULL;

    int inPipe[2];
    int outPipe[2];

    if (pipe(inPipe) == -1)
        return NULL;

    if (pipe(outPipe) == -1)
    {
        close(inPipe[0]);
        close(inPipe[1]);
        return NULL;
    }

    vector<char *> envp;
    envp.reserve(env.size() + 1);

    for (size_t i = 0; i < env.size(); ++i)
        envp.push_back(const_cast<char *>(env[i].c_str()));

    envp.push_back(NULL);

    pid_t pid = fork();

    fcntl(inPipe[0], F_SETFD, FD_CLOEXEC);
    fcntl(inPipe[1], F_SETFD, FD_CLOEXEC);
    fcntl(outPipe[0], F_SETFD, FD_CLOEXEC);
    fcntl(outPipe[1], F_SETFD, FD_CLOEXEC);

    if (pid == -1) {
        close(inPipe[0]);
        close(inPipe[1]);
        close(outPipe[0]);
        close(outPipe[1]);

        return NULL;
    }

    if (pid == 0) {
        close(inPipe[1]);
        close(outPipe[0]);

        if (dup2(inPipe[0], STDIN_FILENO) == -1)
            _exit(127);

        if (dup2(outPipe[1], STDOUT_FILENO) == -1)
            _exit(127);

        close(inPipe[0]);
        close(outPipe[1]);

        char *argv[2];
        argv[0] = const_cast<char *>(scriptPath.c_str());
        argv[1] = NULL;

        execve(scriptPath.c_str(), argv, envp.data());

        _exit(127);
    }

    // Parent
    close(inPipe[0]);
    close(outPipe[1]);

    int flags = fcntl(inPipe[1], F_GETFL, 0);

    if (flags == -1 || fcntl(inPipe[1], F_SETFL, flags | O_NONBLOCK) == -1) {
        close(inPipe[1]);
        close(outPipe[0]);
        kill(pid, SIGKILL);
        waitpid(pid, NULL, 0);
        return NULL;
    }

    flags = fcntl(outPipe[0], F_GETFL, 0);

    if (flags == -1 || fcntl(outPipe[0], F_SETFL, flags | O_NONBLOCK) == -1) {
        close(inPipe[1]);
        close(outPipe[0]);
        kill(pid, SIGKILL);
        waitpid(pid, NULL, 0);
        return NULL;
    }

    CGIprocess *process = new CGIprocess(pid, clientFd, inPipe[1], outPipe[0], 30);

    process->setInputBuffer(request.getBody());

    // Si le body est vide, envoyer immédiatement EOF au CGI.
    if (request.getBody().empty())
        process->closeStdin();

    return process;
}

Response CGIhandler::parseCGIoutput(const string &cgiOutput) {
    Response response;

    size_t headerEnd = cgiOutput.find("\r\n\r\n");
    size_t separatorLength = 4;

    if (headerEnd == string::npos) {
        headerEnd = cgiOutput.find("\n\n");
        separatorLength = 2;
    }

    if (headerEnd == string::npos) {
        response.setStatusCode(HTTP_BAD_GATEWAY);
        response.setHeader("Content-Type", "text/plain");
        response.setBody("502 Invalid CGI output\n");
        return response;
    }

    string headers = cgiOutput.substr(0, headerEnd);
    string body = cgiOutput.substr(headerEnd + separatorLength);

    istringstream stream(headers);
    string line;
    int statusCode = HTTP_OK;

    while (getline(stream, line)) {
        if (!line.empty() && line[line.size() - 1] == '\r')
            line.erase(line.size() - 1);

        size_t colon = line.find(':');
        if (colon == string::npos)
            continue;

        string key = line.substr(0, colon);
        string value = line.substr(colon + 1);
        string lowerKey = key;
        for (size_t i = 0; i < lowerKey.size(); ++i)
            lowerKey[i] = static_cast<char>(tolower(static_cast<unsigned char>(lowerKey[i])));

        size_t first = value.find_first_not_of(" \t");
        if (first != string::npos)
            value.erase(0, first);
        else
            value.clear();

        if (lowerKey == "status") {
            istringstream statusStream(value);
            statusStream >> statusCode;
            continue;
        }

        if (lowerKey != "connection" && lowerKey != "content-length") {
            response.setHeader(key, value);
        }
    }

    ostringstream length;
    length << body.size();

    response.setStatusCode(statusCode);
    response.setHeader("Content-Length", length.str());
    response.setHeader("Connection", "close");
    response.setBody(body);

    return response;
}
