
/* C++ includes */
#include <iostream>
#include <ostream>
#include <string>
#include <cctype>
#include <limits>

/* HPP headers */
#include "../headers/RequestParser.hpp"
#include "../headers/Main.hpp"

using namespace std;

/* Constructor */

RequestParser::RequestParser() {}

RequestParser::~RequestParser() {}

RequestParser::RequestParser(const RequestParser &other) {
	(void)other;
}

RequestParser &RequestParser::operator=(const RequestParser &other) {
	(void)other;
	return *this;
}

/**
 * Parsing utility functions
 */

const string RequestParser::trim(const string& str)
{
    size_t start = str.find_first_not_of(" \t");

    if (start == string::npos)
        return "";

    size_t end = str.find_last_not_of(" \t");

    return str.substr(start, end - start + 1);
}

const string RequestParser::toLower(const string& str)
{
    string result = str;

    for (size_t i = 0; i < result.size(); ++i)
    {
        result[i] = static_cast<char>(
            tolower(static_cast<unsigned char>(result[i]))
        );
    }

    return result;
}

bool RequestParser::isValidToken(const string& str)
{
    const string separators = "()<>@,;:\\\"/[]?={} \t";

    if (str.empty())
        return false;

    for (size_t i = 0; i < str.size(); ++i)
    {
        unsigned char c = static_cast<unsigned char>(str[i]);

        if (c <= 32 || c >= 127 ||
            separators.find(str[i]) != string::npos)
            return false;
    }

    return true;
}

/**
 * Main parsing functions
 */

/* Parse the first line of the request */
int RequestParser::parseRequestLine(const string& line, Request& request)
{
    size_t firstSpace = line.find(' ');
    if (firstSpace == string::npos)
        return INVALID_REQUEST;

    size_t secondSpace = line.find(' ', firstSpace + 1);
    if (secondSpace == string::npos ||
        line.find(' ', secondSpace + 1) != string::npos)
        return INVALID_REQUEST;

    string method = line.substr(0, firstSpace);
    string uri = line.substr(
        firstSpace + 1,
        secondSpace - firstSpace - 1
    );
    string version = line.substr(secondSpace + 1);

    /* Validate the method */
    if (!isValidToken(method))
        return INVALID_REQUEST;

    /* Validate the URI */
    if (uri.empty())
        return INVALID_REQUEST;

    if (uri.size() > 8192)
    {
        request.setStatus(414);
        return INVALID_REQUEST;
    }

    for (size_t i = 0; i < uri.size(); ++i)
    {
        unsigned char c = static_cast<unsigned char>(uri[i]);

        if (c <= 32 || c == 127)
            return INVALID_REQUEST;
    }

    /* Validate the HTTP version */
    if (version != "HTTP/1.1" && version != "HTTP/1.0")
        return INVALID_REQUEST;

    request.setMethod(method);
    request.setUri(uri);
    request.setHttpVersion(version);

    return COMPLETE_REQUEST;
}

/* Validate the request headers */
int RequestParser::validateHeaders(Request& request)
{
    /* HTTP/1.1 requires a Host header */
    if (request.getHttpVersion() == "HTTP/1.1")
    {
        if (!request.hasHeader("host"))
            return INVALID_REQUEST;

        if (trim(request.getHeader("host")).empty())
            return INVALID_REQUEST;
    }

    /* Reject requests containing both Transfer-Encoding and Content-Length */
    if (request.hasHeader("transfer-encoding") &&
        request.hasHeader("content-length"))
        return INVALID_REQUEST;

    if (request.hasHeader("transfer-encoding"))
    {
        string transferEncoding = toLower(trim(request.getHeader("transfer-encoding")));

        if (transferEncoding != "chunked")
            return INVALID_REQUEST;
    }

    return COMPLETE_REQUEST;
}

/* Parse and validate the Content-Length header */
int RequestParser::parseContentLength(const string& value, size_t& length)
{
    string trimmed = trim(value);
    if (trimmed.empty())
        return INVALID_REQUEST;

    length = 0;

    for (size_t i = 0; i < trimmed.size(); ++i)
    {
        if (!isdigit(static_cast<unsigned char>(trimmed[i])))
            return INVALID_REQUEST;

        size_t digit = static_cast<size_t>(trimmed[i] - '0');

        if (length > (numeric_limits<size_t>::max() - digit) / 10)
            return INVALID_REQUEST;

        length = length * 10 + digit;
    }

    return COMPLETE_REQUEST;
}

/* Parse the request headers */
int RequestParser::parseHeaders(const string& buffer, size_t start, size_t end, Request& request)
{
    size_t pos = start;

    while (pos < end)
    {
        size_t lineEnd = buffer.find("\r\n", pos);

        if (lineEnd == string::npos || lineEnd > end)
            return INVALID_REQUEST;

        string line = buffer.substr(pos, lineEnd - pos);

        /* Reject empty lines and obsolete line folding */
        if (line.empty() || line[0] == ' ' || line[0] == '\t')
            return INVALID_REQUEST;

        /* Find the header name/value separator */
        size_t colon = line.find(':');

        if (colon == string::npos)
            return INVALID_REQUEST;

        string name = line.substr(0, colon);
        string value = trim(line.substr(colon + 1));

        /* Validate the header name */
        if (!isValidToken(name))
            return INVALID_REQUEST;

        /* Validate the header value characters */
        for (size_t i = 0; i < value.size(); ++i)
        {
            unsigned char c = static_cast<unsigned char>(value[i]);

            if ((c < 32 && c != '\t') || c == 127)
                return INVALID_REQUEST;
        }

        /* Normalize the header name to lowercase */
        name = toLower(name);

        if (request.hasHeader(name))
        {
            if (name == "host")
                return INVALID_REQUEST;

            if (name == "content-length")
            {
                string previous = trim(request.getHeader(name));
                if (previous != value)
                    return INVALID_REQUEST;
            }
            else if (name == "transfer-encoding")
            {
                string previous = trim(request.getHeader(name));
                if (previous.empty())
                    request.addHeader(name, value);
                else
                    request.addHeader(name, previous + ", " + value);
            }
            else
            {
                request.addHeader(name, request.getHeader(name) + ", " + value);
            }

            pos = lineEnd + 2;
            continue;
        }

        request.addHeader(name, value);

        pos = lineEnd + 2;
    }

    return COMPLETE_REQUEST;
}

/* Main function to parse the request and validate its grammar */
int RequestParser::parseChunkedBody(const string& buffer, size_t bodyStart,
                                    Request& request, size_t& consumed,
                                    size_t maxBodySize)
{
    size_t pos = bodyStart;
    string decoded;

    while (true)
    {
        size_t lineEnd = buffer.find("\r\n", pos);
        if (lineEnd == string::npos)
            return INCOMPLETE_REQUEST;

        string sizeLine = buffer.substr(pos, lineEnd - pos);
        if (sizeLine.empty())
            return INVALID_REQUEST;

        size_t extension = sizeLine.find(';');
        if (extension != string::npos)
            sizeLine.erase(extension);

        sizeLine = trim(sizeLine);
        if (sizeLine.empty())
            return INVALID_REQUEST;

        size_t chunkSize = 0;

        for (size_t i = 0; i < sizeLine.size(); ++i)
        {
            char c = sizeLine[i];
            unsigned int digit;

            if (c >= '0' && c <= '9')
                digit = static_cast<unsigned int>(c - '0');
            else if (c >= 'A' && c <= 'F')
                digit = static_cast<unsigned int>(c - 'A' + 10);
            else if (c >= 'a' && c <= 'f')
                digit = static_cast<unsigned int>(c - 'a' + 10);
            else
                return INVALID_REQUEST;

            if (chunkSize > (numeric_limits<size_t>::max() - digit) / 16)
                return INVALID_REQUEST;

            chunkSize = chunkSize * 16 + digit;
        }

        pos = lineEnd + 2;

        if (chunkSize == 0)
        {
            while (true)
            {
                if (pos + 1 >= buffer.size())
                    return INCOMPLETE_REQUEST;

                size_t trailerEnd = buffer.find("\r\n", pos);
                if (trailerEnd == string::npos)
                    return INCOMPLETE_REQUEST;

                if (trailerEnd == pos)
                {
                    consumed = pos + 2;
                    request.setBody(decoded);
                    return COMPLETE_REQUEST;
                }

                string trailer = buffer.substr(pos, trailerEnd - pos);
                size_t colon = trailer.find(':');
                if (colon == string::npos || colon == 0)
                    return INVALID_REQUEST;

                pos = trailerEnd + 2;
            }
        }

        if (chunkSize > maxBodySize ||
            decoded.size() > maxBodySize - chunkSize)
        {
            request.setStatus(413);
            return INVALID_REQUEST;
        }

        if (pos > buffer.size() ||
            chunkSize > buffer.size() - pos)
            return INCOMPLETE_REQUEST;

        decoded.append(buffer.data() + pos, chunkSize);
        pos += chunkSize;

        if (pos + 2 > buffer.size())
            return INCOMPLETE_REQUEST;

        if (buffer[pos] != '\r' || buffer[pos + 1] != '\n')
            return INVALID_REQUEST;

        pos += 2;
    }
}

int RequestParser::parse(const string& buffer, Request& request, size_t& consumed,
                         size_t maxBodySize)
{
    consumed = 0;

    /* Find the end of the headers */
    size_t headerEnd = buffer.find("\r\n\r\n");

    if (headerEnd == string::npos)
    {
        if (buffer.size() > MAX_HEADER_SIZE)
            return INVALID_REQUEST;
        return INCOMPLETE_REQUEST;
    }

    if (headerEnd + 4 > MAX_HEADER_SIZE)
        return INVALID_REQUEST;

    /* Find the request line */
    size_t lineEnd = buffer.find("\r\n");

    if (lineEnd == string::npos || lineEnd > headerEnd)
        return INVALID_REQUEST;

    request.reset();

    /* Parse the request line */
    string requestLine = buffer.substr(0, lineEnd);

    if (parseRequestLine(requestLine, request) != COMPLETE_REQUEST)
        return INVALID_REQUEST;

    /* Parse the headers */
    if (parseHeaders(
        buffer,
        lineEnd + 2,
        headerEnd,
        request) != COMPLETE_REQUEST)
        return INVALID_REQUEST;

    /* Validate the headers */
    if (validateHeaders(request) != COMPLETE_REQUEST)
        return INVALID_REQUEST;

    /* Retrieve Content-Length */
    size_t contentLength = 0;

    if (request.hasHeader("content-length"))
    {
        if (parseContentLength(
            request.getHeader("content-length"),
            contentLength) != COMPLETE_REQUEST)
            return INVALID_REQUEST;
    }

    /* Check whether the complete body has been received */
    size_t bodyStart = headerEnd + 4;

    if (request.hasHeader("transfer-encoding"))
        return parseChunkedBody(buffer, bodyStart, request, consumed, maxBodySize);

    if (contentLength > maxBodySize)
    {
        request.setStatus(413);
        return INVALID_REQUEST;
    }

    if (contentLength > buffer.size() - bodyStart)
        return INCOMPLETE_REQUEST;

    /* Store the request body */
    request.setBody(buffer.substr(bodyStart, contentLength));

    /* Calculate the number of consumed bytes */
    consumed = bodyStart + contentLength;

    return COMPLETE_REQUEST;
}
