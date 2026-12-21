
/* HPP headers*/
#include "../headers/Config.hpp"
#include "../headers/CGIhandler.hpp"
#include <iostream>
#include <fstream>
#include <sstream>
#include "../headers/RequestHandler.hpp"
#include <climits>
#include <cstdlib>
#include <sys/stat.h>
#include <dirent.h>

/* Constructor */

RequestHandler::RequestHandler()
{
	std::ifstream file("mime.types");

	if (!file.is_open())
		std::cerr << "Failed to open MIME types file" << std::endl;

	std::string line;
	while (std::getline(file, line))
	{
		if (line.empty() || line[0] == '#')
			continue;
		std::stringstream ss(line);
		std::string extension;
		std::string mimeType;
		if (ss >> extension >> mimeType)
		{
			mimeTypesTable[extension] = mimeType;
		}
	}
	file.close();
}

RequestHandler::~RequestHandler() {}

RequestHandler::RequestHandler(const RequestHandler &other)
	: mimeTypesTable(other.mimeTypesTable) {}

RequestHandler &RequestHandler::operator=(const RequestHandler &other)
{
	if (this != &other)
		mimeTypesTable = other.mimeTypesTable;
	return *this;
}

/* Set MIME type based on the file extension */
void RequestHandler::setMimeType(Response &response, const string &uri)
{
	size_t dotPos = uri.find_last_of('.');
	if (dotPos != string::npos)
	{
		std::string extension = uri.substr(dotPos + 1);
		std::map<std::string, std::string>::iterator it = mimeTypesTable.find(extension);

		if (it != mimeTypesTable.end())
		{
			response.setHeader("Content-Type", it->second);
			return;
		}
	}
	response.setHeader("Content-Type", "application/octet-stream"); // Default MIME type : ca lance un download dans le navigateur
}

/* Check if the candidate path is inside the root directory */
bool RequestHandler::isInsideRoot(const std::string& root, const std::string& candidatePath)
{
    char realRoot[PATH_MAX];
    char realCand[PATH_MAX];

    if (realpath(root.c_str(), realRoot) == NULL)
        return false;
    if (realpath(candidatePath.c_str(), realCand) == NULL)
        return false;

    std::string rRoot(realRoot);
    std::string rCand(realCand);

    if (rCand.compare(0, rRoot.size(), rRoot) != 0)
        return false;

    return (rCand.size() == rRoot.size()) || (rCand[rRoot.size()] == '/');
}

/* Verify if the target path is ok */
bool RequestHandler::isPathTargetValid(const std::string &root, const std::string &filePath)
{
	struct stat st;

	if (stat(filePath.c_str(), &st) == 0)
	{
		if (S_ISDIR(st.st_mode))
			return false; // Target is a directory
		if (S_ISREG(st.st_mode))
			return isInsideRoot(root, filePath);
	}

	size_t lastSlashPos = filePath.find_last_of('/');
	std::string parentDir = (lastSlashPos == std::string::npos) ? "." : filePath.substr(0, lastSlashPos);
	std::string fileName = (lastSlashPos == std::string::npos) ? filePath : filePath.substr(lastSlashPos + 1);

	if (parentDir.empty())
		parentDir = "/";
	if (fileName.empty() || fileName == "." || fileName == "..")
		return false;

	char realRoot[PATH_MAX];
	if (realpath(root.c_str(), realRoot) == NULL)
		return false;

	std::string current = parentDir;
	char resolved[PATH_MAX];

	while (realpath(current.c_str(), resolved) == NULL)
    {
        size_t slash = current.find_last_of('/');
        if (slash == std::string::npos)
            return false;
        current = (slash == 0) ? "/" : current.substr(0, slash);
    }

    std::string rRoot(realRoot);
    std::string rCurrent(resolved);

    if (rCurrent.compare(0, rRoot.size(), rRoot) != 0)
        return false;

    return (rCurrent.size() == rRoot.size()) || (rCurrent[rRoot.size()] == '/');
}

/* find the longest matching location for the given URI */
static const LocationConfig *findLocation(const Config &config, const std::string &uri)
{
    const std::vector<LocationConfig> &locs = config.getLocations();
    const LocationConfig *best = NULL;

    for (size_t i = 0; i < locs.size(); ++i)
    {
        const std::string &p = locs[i].getPath();
        if (uri.compare(0, p.size(), p) == 0)
        {
            if (p == "/" || uri.size() == p.size() || uri[p.size()] == '/')
            {
                if (best == NULL || p.size() > best->getPath().size())
                    best = &locs[i];
            }
        }
    }
    return best;
}

/* Check if the request method is allowed for the given location */
static bool methodAllowed(const LocationConfig *loc, const std::string &method)
{
    if (!loc)
        return false;

    const std::vector<std::string> &methods = loc->getAllowedMethods();
    for (size_t i = 0; i < methods.size(); ++i)
    {
        if (methods[i] == method)
            return true;
        if (method == "HEAD" && methods[i] == "GET")
            return true;
    }
    return false;
}

bool RequestHandler::isCGI(const Request &request, const Config &config) const
{
	const LocationConfig *loc = findLocation(config, request.getUri());

    if (!methodAllowed(loc, request.getMethod()))
        return false;

    std::string uri = request.getUri();

    size_t queryPos = uri.find('?');

    if (queryPos != std::string::npos)
        uri = uri.substr(0, queryPos);

    if (uri.compare(0, 8, "/cgi-bin") != 0)
        return false;

    if (uri.size() > 8 && uri[8] != '/')
        return false;

    size_t dotPos = uri.find_last_of('.');

    if (dotPos == std::string::npos)
        return false;

    std::string extension = uri.substr(dotPos + 1);

    return extension == "py"
        || extension == "pl"
        || extension == "php"
        || extension == "sh";
}

static bool percentDecode(const std::string &input, std::string &output)
{
    output.clear();

    for (size_t i = 0; i < input.size(); ++i)
    {
        unsigned char c = static_cast<unsigned char>(input[i]);

        if (c == '%')
        {
            if (i + 2 >= input.size())
                return false;

            char hex[3] = { input[i + 1], input[i + 2], '\0' };
            char *end = NULL;
            long value = strtol(hex, &end, 16);

			if (end == NULL || *end != '\0' || value < 0 || value > 255)
                return false;

            c = static_cast<unsigned char>(value);
            i += 2;
        }

        if (c == 0 || c == '\\')
            return false;

        output.push_back(static_cast<char>(c));
    }

    return true;
}

static bool hasTraversal(const std::string &path)
{
    size_t pos = 0;

    while (pos <= path.size())
    {
        size_t slash = path.find('/', pos);
        std::string segment;

        if (slash == std::string::npos)
            segment = path.substr(pos);
        else
            segment = path.substr(pos, slash - pos);

        if (segment == ".." || segment == ".")
            return true;

        if (slash == std::string::npos)
            break;

        pos = slash + 1;
    }

    return false;
}

/* Process the client's request and prepare the HTTP response */
Response RequestHandler::process(const Request &request, const Config &config)
{
	// std::cout << "\nREQUEST IS ->>>\n" << request << "<<<- END\n" << std::endl;
	Response response;

	const LocationConfig *loc = findLocation(config, request.getUri());

	if (!methodAllowed(loc, request.getMethod()))
		return handleMethodNotAllowed(response, loc);

	string rawUri = request.getUri();
	size_t queryPos = rawUri.find('?');
	string uri = (queryPos != string::npos) ? rawUri.substr(0, queryPos) : rawUri;
    std::string decodedUri;

    if (!percentDecode(uri, decodedUri) || hasTraversal(decodedUri))
    {
        response.setStatusCode(HTTP_FORBIDDEN);
        response.setHeader("Content-Type", "text/plain");
        response.setHeader("Connection", "close");
        response.setBody("403 Forbidden\n");
        return response;
    }

    uri = decodedUri;

    if (isCGI(request, config))
    {
        response.setStatusCode(HTTP_INTERNAL_SERVER_ERROR);
        response.setHeader("Content-Type", "text/plain");
        response.setBody("CGI must be handled asynchronously\n");
        return response;
    }

    string filePath = config.getRoot() + uri;

    setMimeType(response, request.getUri());

    if (request.getMethod() == "GET" || request.getMethod() == "HEAD")
    {
        response = handleGet(response, filePath, config, uri, request);
        if (request.getMethod() == "HEAD")
            response.setSuppressBody(true);
        return response;
    }

    if (request.getMethod() == "POST")
        return handlePost(response, request, filePath, config);

    if (request.getMethod() == "DELETE")
        return handleDelete(response, filePath, config);

    return handleMethodNotAllowed(response, loc);
}

/* Handle unsupported HTTP method */
Response RequestHandler::handleMethodNotAllowed(Response response, const LocationConfig *location)
{
    response.setStatusCode(HTTP_METHOD_NOT_ALLOWED);
    response.setHeader("Content-Type", "text/plain");
    response.setHeader("Connection", "close");

    std::string allow;
    if (location)
    {
        const std::vector<std::string> &methods = location->getAllowedMethods();
        for (size_t i = 0; i < methods.size(); ++i)
        {
            if (!allow.empty())
                allow += ", ";
            allow += methods[i];
        }
    }

    if (allow.empty())
        allow = "GET, POST, DELETE";

    response.setHeader("Allow", allow);
    response.setBody("405 Method Not Allowed\n");

    return response;
}

/* Handle GET request */
Response RequestHandler::handleGet(Response response, std::string filePath,
									const Config &config, const std::string &uri,
									const Request &request)
{
	struct stat st;
	if (!filePath.empty() && (filePath[filePath.length() - 1] == '/' ||
        (stat(filePath.c_str(), &st) == 0 && S_ISDIR(st.st_mode))))
    {
        if (filePath[filePath.length() - 1] != '/')
            filePath += '/';

        const LocationConfig *location = findLocation(config, uri);
        std::string indexName = location ? location->getIndex() : config.getIndex();
        if (indexName.empty())
            indexName = "index.html";

        std::string indexPath = filePath + indexName;
        if (stat(indexPath.c_str(), &st) == 0 && S_ISREG(st.st_mode))
        {
            filePath = indexPath;
            response.setHeader("Content-Type", "text/html");
        }
        else
        {
            if (!location || !location->getAutoIndex())
            {
                response.setStatusCode(HTTP_FORBIDDEN);
                response.setHeader("Content-Type", "text/plain");
                response.setHeader("Connection", "close");
                response.setBody("403 Forbidden\n");
                return response;
            }

            std::string directoryPath = filePath;
            DIR *dir = opendir(directoryPath.c_str());
            if (!dir)
            {
                response.setStatusCode(HTTP_NOT_FOUND);
                response.setHeader("Content-Type", "text/plain");
                response.setHeader("Connection", "close");
                response.setBody("404 Not Found\n");
                return response;
            }

            std::string body =
                "<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>Index</title></head><body><ul>";
            struct dirent *entry;

            while ((entry = readdir(dir)) != NULL)
            {
                std::string name = entry->d_name;
                if (name == "." || name == "..")
                    continue;

                body += "<li><a href=\"";
                body += name;
                body += "\">";
                body += name;
                body += "</a></li>";
            }

            closedir(dir);
            body += "</ul></body></html>";

            response.setStatusCode(HTTP_OK);
            response.setHeader("Content-Type", "text/html");
            response.setHeader("Connection", "close");
            response.setBody(body);
            return response;
        }
    }

	if (stat(filePath.c_str(), &st) != 0)
	{
		if (!isPathTargetValid(config.getRoot(), filePath))
		{
			response.setStatusCode(HTTP_FORBIDDEN);
			response.setHeader("Content-Type", "text/plain");
			response.setHeader("Connection", "close");
			response.setBody("403 Forbidden\n");
			return response;
		}
		response.setStatusCode(HTTP_NOT_FOUND);
		response.setHeader("Content-Type", "text/plain");
		response.setHeader("Connection", "close");
		response.setBody("404 Not Found\n");
		return response;
	}

	if (!isInsideRoot(config.getRoot(), filePath)) {
		response.setStatusCode(HTTP_FORBIDDEN);
		response.setHeader("Content-Type", "text/plain");
		response.setHeader("Connection", "close");
		response.setBody("403 Forbidden\n");
		return response;
	}

	std::ifstream file(filePath.c_str(), std::ios::binary);
	if (file.is_open()) {
		std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
		file.close();

		// Simple cookies handling
		if (uri == "/cookie_test/index.html" || uri == "/cookie_test/")
		{
			std::string cookieValue = request.getHeader("cookie");
			size_t index = 0;
			if (cookieValue.empty())
			{
				response.setHeader("Set-Cookie", "poke=0");
				index = 0;
			}
			if (cookieValue == "poke=0")
			{
				response.setHeader("Set-Cookie", "poke=0");
				index = 0;
			}
			else if (cookieValue == "poke=1")
			{
				response.setHeader("Set-Cookie", "poke=1");
				index = 1;
			}
			else if (cookieValue == "poke=2")
			{
				response.setHeader("Set-Cookie", "poke=2");
				index = 2;
			}
			const char *img[3] = {"/poke0.png",
									"/poke1.png",
									"/poke2.png"};
			size_t pos = content.find("/poke0.png");
			if (pos != std::string::npos)
				content.replace(pos, std::string("/poke1.png").length(), img[index]);
			response.setHeader("Content-Type", "text/html");
		}


		response.setBody(content);
		response.setStatusCode(HTTP_OK);
	}
	else {
		response.setStatusCode(HTTP_INTERNAL_SERVER_ERROR);
		response.setHeader("Content-Type", "text/plain");
		response.setBody("500 Internal Server Error\n");
	}
	response.setHeader("Connection", "close");
	return response;
}

/* Handle POST request */
Response RequestHandler::handlePost(Response response, const Request &request, std::string filePath, const Config &config)
{
	if (request.getUri() == "/cookie_test/next-poke")
	{
		std::string cookieValue = request.getHeader("Cookie");
		int next;
		if (cookieValue == "poke=0")
			next = 1;
		else if (cookieValue == "poke=1")
			next = 2;
		else
			next = 0;

		response.setStatusCode(303);
		response.setHeader("Set-Cookie", "poke=" + std::string(1, static_cast<char>('0' + next)));
		response.setHeader("Location", "/cookie_test/index.html");
		response.setHeader("Connection", "close");
		return response;
	}
	if (request.getBody().size() > config.getClientMaxBodySize())
	{
        response.setStatusCode(HTTP_PAYLOAD_TOO_LARGE);
		response.setHeader("Content-Type", "text/plain");
		response.setHeader("Connection", "close");
        response.setBody("413 Payload Too Large\n");
		return response;
    }

	if (!isPathTargetValid(config.getRoot(), filePath))
	{
		response.setStatusCode(HTTP_FORBIDDEN);
		response.setHeader("Content-Type", "text/plain");
		response.setHeader("Connection", "close");
		response.setBody("403 Forbidden\n");
		return response;
	}

	std::ofstream file(filePath.c_str(), std::ios::binary);

	if (!file.is_open())
	{
		response.setStatusCode(HTTP_INTERNAL_SERVER_ERROR);
		response.setHeader("Content-Type", "text/plain");
		response.setHeader("Connection", "close");
		response.setBody("500 Internal Server Error\n");
		return response;
	}

	file.write(request.getBody().c_str(), request.getBody().size());
	file.close();
	response.setStatusCode(HTTP_CREATED);
	response.setHeader("Content-Type", "text/plain");
	response.setHeader("Connection", "close");
	response.setBody("201 Created\n");

	return response;
}

/* Handle DELETE request */
Response RequestHandler::handleDelete(Response response, std::string filePath, const Config &config)
{
    struct stat st;

    if (stat(filePath.c_str(), &st) != 0)
	{
		if (!isPathTargetValid(config.getRoot(), filePath))
		{
			response.setStatusCode(HTTP_FORBIDDEN);
			response.setHeader("Content-Type", "text/plain");
			response.setHeader("Connection", "close");
			response.setBody("403 Forbidden\n");
			return response;
		}
		response.setStatusCode(HTTP_NOT_FOUND);
		response.setHeader("Content-Type", "text/plain");
		response.setHeader("Connection", "close");
		response.setBody("404 Not Found\n");
		return response;
    }

    if (!isInsideRoot(config.getRoot(), filePath) || S_ISDIR(st.st_mode))
	{
		response.setStatusCode(HTTP_FORBIDDEN);
		response.setHeader("Content-Type", "text/plain");
		response.setHeader("Connection", "close");
		response.setBody("403 Forbidden\n");
		return response;
	}

    if (std::remove(filePath.c_str()) != 0)
	{
		response.setStatusCode(HTTP_INTERNAL_SERVER_ERROR);
		response.setHeader("Content-Type", "text/plain");
		response.setHeader("Connection", "close");
		response.setBody("500 Internal Server Error\n");
		return response;
    }

	response.setStatusCode(HTTP_OK);
	response.setHeader("Content-Type", "text/plain");
	response.setHeader("Connection", "close");
	response.setBody("File deleted successfully\n");

    return response;
}
