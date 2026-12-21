
#pragma once

#include "Request.hpp"
#include "Response.hpp"
#include "Config.hpp"

class RequestHandler {
    public:
        RequestHandler();
        ~RequestHandler();

		RequestHandler(const RequestHandler &other);
		RequestHandler &operator=(const RequestHandler &other);

        Response process(const Request &request, const Config &config);

        bool isCGI(const Request &request, const Config &config) const;

    private:
        Response handleGet(Response response, std::string filePath, const Config &config,
                           const std::string &uri, const Request &request);
        Response handlePost(Response response, const Request &request, std::string filePath, const Config &config);
        Response handleDelete(Response response, std::string filePath, const Config &config);
        Response handleMethodNotAllowed(Response response, const LocationConfig *location);

        void setMimeType(Response &response, const std::string &uri);
        bool isInsideRoot(const std::string& root, const std::string& candidatePath);
        bool isPathTargetValid(const std::string &root, const std::string &filePath);

        std::map<std::string, std::string> mimeTypesTable;
};
