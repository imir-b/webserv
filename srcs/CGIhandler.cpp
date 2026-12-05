#include "../headers/CGIhandler.hpp"
#include <unistd.h>
#include <iostream>
#include <sys/wait.h>
#include <fcntl.h>
#include <cstdlib>
#include <sstream>

CGIhandler::CGIhandler() {}

CGIhandler::CGIhandler(const CGIhandler &other) : env(other.env) {}

CGIhandler& CGIhandler::operator=(const CGIhandler &other)
{
	if (this != &other)
		env = other.env;
	return *this;
}

CGIhandler::~CGIhandler() {}

void CGIhandler::buildEnv(const Request &request, const Config &config)
{
	string queryString = request.getUri().substr(request.getUri().find('?') + 1);
	string scriptName = request.getUri().substr(0, request.getUri().find('?'));

	env.push_back("REQUEST_METHOD=" + request.getMethod());
	env.push_back("QUERY_STRING=" + queryString);
	env.push_back("CONTENT_LENGTH=" + request.getHeader("Content-Length"));
	env.push_back("CONTENT_TYPE=" + request.getHeader("Content-Type"));
	env.push_back("SCRIPT_NAME=" + scriptName);
	env.push_back("SCRIPT_FILENAME=" + config.getRoot() + scriptName);
	env.push_back("SERVER_PROTOCOL=" + request.getHttpVersion());
	env.push_back("GATEWAY_INTERFACE=CGI/1.1");
}

Response CGIhandler::parseCGIoutput(Response &response, string &cgiOutput)
{
	size_t headerEnd = cgiOutput.find("\r\n\r\n");
	if (headerEnd == string::npos)
	{
		response.setStatusCode(HTTP_INTERNAL_SERVER_ERROR);
		response.setHeader("Content-Type", "text/plain");
		response.setBody("Invalid CGI output: missing headers");
		return response;
	}

	string headers = cgiOutput.substr(0, headerEnd);
	string body = cgiOutput.substr(headerEnd + 4); // +4 to skip the "\r\n\r\n" -> a voir si on gere aussi le \n\n
	ostringstream bodySize;
	bodySize << body.size();
	response.setHeader("Content-Length", bodySize.str());

	std::istringstream headerStream(headers);
	std::string line;
	while (std::getline(headerStream, line))
	{
		size_t colonPos = line.find(':');
		if (colonPos != string::npos)
		{
			string key = line.substr(0, colonPos);
			string value = line.substr(colonPos + 1);
			value.erase(0, value.find_first_not_of(" \t"));
			response.setHeader(key, value);
		}
	}

	response.setStatusCode(HTTP_OK);
	response.setBody(body);
	return response;
}

// - verifier que le script est exécutable
// - pipe fork dup2 execve
// - transformer la sortie du script en réponse HTTP
Response CGIhandler::handleCGI(const Request &request, Response &response, const Config &config)
{
	buildEnv(request, config);
	
	string scriptPath = config.getRoot() + request.getUri().substr(0, request.getUri().find('?'));
	char *argv[] = {const_cast<char *>(scriptPath.c_str()), NULL};
	char *envp[] = {
		const_cast<char *>(env[0].c_str()),
		const_cast<char *>(env[1].c_str()),
		const_cast<char *>(env[2].c_str()),
		const_cast<char *>(env[3].c_str()),
		const_cast<char *>(env[4].c_str()),
		const_cast<char *>(env[5].c_str()),
		const_cast<char *>(env[6].c_str()),
		const_cast<char *>(env[7].c_str()),
		NULL
	};
	for (size_t i = 0; i < env.size(); ++i)
		envp[i] = const_cast<char *>(env[i].c_str());
	envp[env.size()] = NULL;
	
	int inPipe[2];
	int outPipe[2];
	if (pipe(inPipe) == -1 || pipe(outPipe) == -1)
	{
		response.setStatusCode(HTTP_INTERNAL_SERVER_ERROR);
		response.setHeader("Content-Type", "text/plain");
		response.setHeader("Connection", "close");
		response.setBody("500 Internal Server Error\n");
		return response;
	}

	pid_t pid = fork();
	if (pid < 0)
	{
		close(inPipe[0]);
		close(inPipe[1]);
		close(outPipe[0]);
		close(outPipe[1]);
		response.setStatusCode(HTTP_INTERNAL_SERVER_ERROR);
		response.setHeader("Content-Type", "text/plain");
		response.setHeader("Connection", "close");
		response.setBody("500 Internal Server Error\n");
		return response;
	}

	// processus enfant
	if (pid == 0)
	{
		close(inPipe[1]);
		close(outPipe[0]);

		if (dup2(inPipe[0], STDIN_FILENO) == -1 || dup2(outPipe[1], STDOUT_FILENO) == -1)
		{
			close(inPipe[0]);
			close(outPipe[1]);
			exit(1);
		}
		close(inPipe[0]);
		close(outPipe[1]);

		execve(scriptPath.c_str(), argv, envp);
		std::cerr << "Error executing CGI script --> execve failed" << std::endl; // debug
		exit(1);
	}

	// processus parent
	close(inPipe[0]);
	close(outPipe[1]);
	const std::string &body = request.getBody();
	size_t totalWritten = 0;
	while (totalWritten < body.size())
	{
		ssize_t written = write(inPipe[1], body.c_str() + totalWritten, body.size() - totalWritten);
		if (written == -1)
			break;
		totalWritten += static_cast<size_t>(written);
	}
	close(inPipe[1]);

	string cgiOutput;
	char buffer[1024];
	ssize_t bytesRead;
	while ((bytesRead = read(outPipe[0], buffer, sizeof(buffer))) > 0)
		cgiOutput.append(buffer, static_cast<size_t>(bytesRead));
	close(outPipe[0]);

	int status;
	waitpid(pid, &status, 0);

	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
	{
		response.setStatusCode(HTTP_INTERNAL_SERVER_ERROR);
		response.setHeader("Content-Type", "text/plain");
		response.setHeader("Connection", "close");
		response.setBody("500 Internal Server Error\n");
		return response;
	}

	parseCGIoutput(response, cgiOutput);
	response.setHeader("Connection", "close");
	return response;
}
// a mettre dans la reponse HTTP :
// - le status code (200, 404, 500, etc.)
// - les headers (Content-Type, Content-Length, etc.)
// - Connection: close
