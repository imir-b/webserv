/* C++ includes */
#include <cctype>
#include <sstream>

/* HPP headers */
#include "../headers/Response.hpp"

static bool equalsIgnoreCaseAscii(const string &a, const string &b)
{
    if (a.size() != b.size())
        return false;

    for (size_t i = 0; i < a.size(); ++i)
    {
        if (tolower(static_cast<unsigned char>(a[i])) !=
            tolower(static_cast<unsigned char>(b[i])))
            return false;
    }

    return true;
}

/* Constructor */
Response::Response() : statusCode(HTTP_OK), suppressBody(false) {}

Response::~Response() {}

Response::Response(const Response &other)
	: statusCode(other.statusCode),
	  headers(other.headers),
	  body(other.body),
	  suppressBody(other.suppressBody) {}

Response &Response::operator=(const Response &other) {
	if (this != &other) {
		statusCode = other.statusCode;
		headers = other.headers;
		body = other.body;
		suppressBody = other.suppressBody;
	}
	return *this;
}

/* Set HTTP status code */
void Response::setStatusCode(int code)
{
    statusCode = code;
}

/* Set or update a response header */
void Response::setHeader(const string &name, const string &value)
{
    for (map<string, string>::iterator it = headers.begin(); it != headers.end(); ++it)
    {
        if (equalsIgnoreCaseAscii(it->first, name))
        {
            headers.erase(it);
            break;
        }
    }

    headers[name] = value;
}

/* Set response body */
void Response::setBody(const string &body)
{
    this->body = body;
}

void Response::setSuppressBody(bool suppress)
{
    suppressBody = suppress;
}

/* Get HTTP reason phrase corresponding to status code */
string Response::getReasonPhrase(void) const
{
    switch (statusCode)
    {
        case HTTP_OK:
            return "OK";

        case HTTP_CREATED:
            return "Created";

        case HTTP_NO_CONTENT:
            return "No Content";

        case HTTP_URI_TOO_LONG:
            return "URI Too Long";

        case HTTP_BAD_REQUEST:
            return "Bad Request";

        case HTTP_FORBIDDEN:
            return "Forbidden";

        case HTTP_NOT_FOUND:
            return "Not Found";

        case HTTP_METHOD_NOT_ALLOWED:
            return "Method Not Allowed";

        case HTTP_PAYLOAD_TOO_LARGE:
            return "Content Too Large";

        case HTTP_INTERNAL_SERVER_ERROR:
            return "Internal Server Error";

        case HTTP_NOT_IMPLEMENTED:
            return "Not Implemented";

		case HTTP_BAD_GATEWAY:
			return "Bad Gateway";

		case HTTP_GATEWAY_TIMEOUT:
			return "Gateway Timeout";

		case HTTP_REQUEST_TIMEOUT:
			return "Request Timeout";
        default:
            return "Unknown";
    }
}

/* Convert Response object into a raw HTTP response */
string Response::serialize(void) const
{
    ostringstream response;
    bool hasContentLength = false;

    /* Status line */
    response << "HTTP/1.1 " << statusCode << " " << getReasonPhrase() << "\r\n";

    /* Response headers */
    for (map<string, string>::const_iterator it = headers.begin(); it != headers.end(); ++it)
    {
        if (equalsIgnoreCaseAscii(it->first, "content-length"))
            hasContentLength = true;

        response << it->first << ": " << it->second << "\r\n";
    }

    /* Add Content-Length only once if not already present */
    if (!hasContentLength)
        response << "Content-Length: " << body.size() << "\r\n";

    /* End of headers */
    response << "\r\n";

    /* Response body */
    if (!suppressBody)
        response << body;

    return response.str();
}
