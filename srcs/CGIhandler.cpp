#include "../headers/CGIhandler.hpp"
#include <unistd.h>
#include <iostream>
#include <sys/wait.h>
#include <fcntl.h>
#include <cstdlib>
#include <sstream>
#include <sys/stat.h>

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
	env.clear();
	const string &uri = request.getUri();
	size_t queryPos = uri.find('?');
	string scriptName = (queryPos != string::npos) ? uri.substr(0, queryPos) : uri;
	string queryString = (queryPos != string::npos) ? uri.substr(queryPos + 1) : "";
	// string queryString = request.getUri().substr(request.getUri().find('?') + 1);
	// string scriptName = request.getUri().substr(0, request.getUri().find('?'));

	// std::cout << request << std::endl;

	env.push_back("REQUEST_METHOD=" + request.getMethod());
	env.push_back("QUERY_STRING=" + queryString);
	string contentLength = request.getHeader("Content-Length");
	if (contentLength.empty())
		contentLength = request.getHeader("content-length");
	if (contentLength.empty())
	{
		ostringstream ss;
		ss <<request.getBody().size();
		contentLength = ss.str();
	}
	env.push_back("CONTENT_LENGTH=" + contentLength);
	// std::cerr << "CONTENT LENGTH: " + contentLength << std::endl;
	// std::cerr << "REAL CONTENT LENGTH: " << request.getBody().size() << std::endl;
	env.push_back("CONTENT_TYPE=" + request.getHeader("content-type"));
	env.push_back("SCRIPT_NAME=" + scriptName);
	env.push_back("SCRIPT_FILENAME=" + config.getRoot() + scriptName);
	env.push_back("SERVER_PROTOCOL=" + request.getHttpVersion());
	env.push_back("GATEWAY_INTERFACE=CGI/1.1");
}

Response CGIhandler::parseCGIoutput(Response &response, string &cgiOutput)
{
	// On parse la sortie du script CGI pour extraire les headers et le corps de la reponse
	size_t headerEnd = cgiOutput.find("\r\n\r\n");
	size_t sepLen = 4; // Length of the separator "\r\n\r\n"
	if (headerEnd == string::npos)
	{
		headerEnd = cgiOutput.find("\n\n");
		sepLen = 2; // Length of the separator "\n\n"
	}
	if (headerEnd == string::npos)
	{
		response.setStatusCode(HTTP_BAD_GATEWAY);
		response.setHeader("Content-Type", "text/plain");
		response.setBody("502 Invalid CGI output: missing headers");
		return response;
	}

	string headers = cgiOutput.substr(0, headerEnd);
	string body = cgiOutput.substr(headerEnd + sepLen);
	ostringstream bodySize;
	bodySize << body.size();
	response.setHeader("Content-Length", bodySize.str());

	std::istringstream headerStream(headers);
	std::string line;
	while (std::getline(headerStream, line))
	{
		if (!line.empty() && line[line.size() - 1] == '\r')
			line.erase(line.size() - 1); // on enleve le \r a la fin de la ligne si present
		size_t colonPos = line.find(':');
		if (colonPos != string::npos)
		{
			string key = line.substr(0, colonPos);
			string value = line.substr(colonPos + 1);
			size_t firstNonSpace = value.find_first_not_of(" \t");
			if (firstNonSpace != string::npos)
				value.erase(0, firstNonSpace); // on enleve les espaces au debut de la valeur
			response.setHeader(key, value);
		}
	}

	response.setStatusCode(HTTP_OK);
	response.setBody(body);
	return response;
}

// - transformer la sortie du script en réponse HTTP
Response CGIhandler::handleCGI(const Request &request, Response &response, const Config &config)
{
	buildEnv(request, config);
	
	const string &uri = request.getUri();
	size_t queryPos = uri.find('?');
	string scriptName = (queryPos != string::npos) ? uri.substr(0, queryPos) : uri;
	string scriptPath = config.getRoot() + scriptName;

	// std::cerr << "====> DEBUG <====" << std::endl;
	// std::cerr << request << std::endl;
	// std::cerr << "====> DEBUG <====" << std::endl;
	// std::cerr << "BODY\n" << request.getBody() << std::endl;
	// std::cerr << "ENV\n";
	// for (size_t i = 0; i < env.size(); ++i)
	// 	std::cerr << env[i] << std::endl;
	// std::cerr << "====> FIN DEBUG <====" << std::endl;

	// Verifier que le fichier existe
	struct stat st;
	if (stat(scriptPath.c_str(), &st) == -1)
	{
		response.setStatusCode(HTTP_NOT_FOUND);
		response.setHeader("Content-Type", "text/plain");
		response.setHeader("Connection", "close");
		response.setBody("404 Not Found: " + scriptPath);
		return response;
	}
	if (!S_ISREG(st.st_mode))
	{
		response.setStatusCode(HTTP_NOT_FOUND);
		response.setHeader("Content-Type", "text/plain");
		response.setHeader("Connection", "close");
		response.setBody("404 Not Found: " + scriptPath + " is not a regular file");
		return response;
	}
	
	// Vérifier si le script est exécutable
	if (access(scriptPath.c_str(), X_OK) == -1)
	{
		response.setStatusCode(HTTP_FORBIDDEN);
		response.setHeader("Content-Type", "text/plain");
		response.setHeader("Connection", "close");
		response.setBody("403 Forbidden: CGI script is not executable");
		return response;
	}
	
	vector<char *> envp;
	for (size_t i = 0; i < env.size(); ++i)
		envp.push_back(const_cast<char *>(env[i].c_str()));
	envp.push_back(NULL); // Ajouter un pointeur NULL a la fin du tableau pour execve
	
	char *argv[] = {const_cast<char *>(scriptPath.c_str()), NULL};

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

		execve(scriptPath.c_str(), argv, &envp[0]); // envp est un vector mais du coup l envoyer comme un tableau de char* est possible en prenant l'adresse du premier element (car contiguous memory)
		std::cerr << "Error executing CGI script --> execve failed" << std::endl; // debug

		// ne pas oublier de quitter proprement le processus enfant ici si execve échoue
		_exit(1);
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

	int status = 0;
	waitpid(pid, &status, 0);

	// <<<--- voir ou on gere le timeout du script CGI, si le script met trop de temps a repondre, on peut tuer le processus et renvoyer une erreur 504 Gateway Timeout
	// mais du coup si on fait un kill ici ou alors on gere de facon non bloquante dans la boucle poll/select/epoll, mais du coup on peut pas faire un waitpid bloquant, il faut faire un waitpid non bloquant et check le status du processus, si le processus est toujours vivant apres un certain temps, on le tue et on renvoie une erreur 504 Gateway Timeout
	//
	// <<<--- test avec un bin qui sleep 10 -> voir si les autres clients sont bloques ou pas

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
