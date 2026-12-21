
/* LibC includes */
#include <unistd.h>
#include <fcntl.h>

/* C++ incldues */
#include <iostream>
#include <limits>

/* HPP headers */
#include "../headers/ConfigParser.hpp"

ConfigParser::ConfigParser() {}

ConfigParser::~ConfigParser() {}

ConfigParser::ConfigParser(const ConfigParser &other) {
	(void)other;
}

ConfigParser &ConfigParser::operator=(const ConfigParser &other) {
	(void)other;
	return *this;
}

bool ConfigParser::isSeparator(char c) const
{
    return (isspace(static_cast<unsigned char>(c)) || c == '{' || c == '}' || c == ';');
}

/* Tokenize content to parse it easier */
vector<string> ConfigParser::tokenize(const string &content)
{
    vector<string> tokens;
    string current;
    size_t i = 0;

    while (i < content.size())
    {
        char c = content[i];

        if (isspace(static_cast<unsigned char>(c))) {
            i++;
            continue;
        }

        if (c == '#') {
            while (i < content.size() && content[i] != '\n')
                i++;
            continue;
        }

        if (c == '{' || c == '}' || c == ';') {
            tokens.push_back(string(1, c));
            i++;
            continue;
        }

        current.clear();

        while (i < content.size() && !isSeparator(content[i]) && content[i] != '#') {
            current += content[i];
            i++;
        }

        if (!current.empty())
            tokens.push_back(current);
    }

    return tokens;
}

/* Try to open and read configuration file */
int ConfigParser::readConfigFile(const string &filename, string &content) {
    int fd = open(filename.c_str(), O_RDONLY);

    if (fd < 0) {
        std::cerr << "Failed to open " << filename << std::endl;
        return -1;
    }

    char buffer[1024];
    ssize_t bytesRead;

    while ((bytesRead = read(fd, buffer, sizeof(buffer))) > 0)
        content.append(buffer, static_cast<size_t>(bytesRead));

    close(fd);

    if (bytesRead < 0) {
        std::cerr << "Failed to read " << filename << std::endl;
        return -1;
    }

    return 0;
}

/* Parse tokens to fill LocationConfig class */
static int parse_location(LocationConfig &config, vector<string> &tokens, size_t &pos) {

    if (pos + 2 >= tokens.size())
        return -1;

    if (tokens[pos + 1].empty())
        return -1;

    config.setPath(tokens[pos + 1]);

    if (tokens[pos + 2] != "{")
        return -1;

    pos += 3;

    while (pos < tokens.size() && tokens[pos] != "}") {

        if (tokens[pos] == "root") {
            if (pos + 2 >= tokens.size() || tokens[pos + 1].empty() || tokens[pos + 2] != ";")
                return -1;

            config.setRoot(tokens[pos + 1]);
            pos += 3;
        }
        else if (tokens[pos] == "index") {
            if (pos + 2 >= tokens.size() || tokens[pos + 1].empty() || tokens[pos + 2] != ";")
                return -1;

            config.setIndex(tokens[pos + 1]);
            pos += 3;
        }
        else if (tokens[pos] == "allowed_methods") {
            vector<string> methods;

            pos++;

            while (pos < tokens.size() && tokens[pos] != ";") {
                if (tokens[pos] != "GET" && tokens[pos] != "POST" &&
                    tokens[pos] != "DELETE" && tokens[pos] != "HEAD")
                    return -1;
                methods.push_back(tokens[pos]);
                pos++;
            }

            if (pos >= tokens.size() || methods.empty())
                return -1;

            config.setAllowedMethod(methods);
            pos++;
        }
        else if (tokens[pos] == "autoindex") {
            if (pos + 2 >= tokens.size() || tokens[pos + 2] != ";")
                return -1;

            if (tokens[pos + 1] == "on")
                config.setAutoIndex(true);
            else if (tokens[pos + 1] == "off")
                config.setAutoIndex(false);
            else
                return -1;

            pos += 3;
        }
        else
            return -1;
    }

    if (pos >= tokens.size() || tokens[pos] != "}")
        return -1;

    pos++;

    return 0;
}

static int parse_directive(Config &config, const vector<string> &tokens, size_t pos) {
    if (pos + 2 >= tokens.size())
        return -1;

    const string &directive = tokens[pos];
    const string &value = tokens[pos + 1];

    if (value.empty() || tokens[pos + 2] != ";")
        return -1;

    if (directive == "listen") {
        string host = "0.0.0.0";
        string portStr = value;

        size_t separator = value.find(':');

        if (separator != string::npos) {
            host = value.substr(0, separator);
            portStr = value.substr(separator + 1);

            if (host.empty() || portStr.empty())
                return -1;
        }

        char *end;
        long port = strtol(portStr.c_str(), &end, 10);

        if (*end != '\0' || port < 1 || port > 65535)
            return -1;

        config.setHost(host);
        config.setListen(static_cast<int>(port));
    }
    else if (directive == "server_name")
        config.setServerName(value);
    else if (directive == "root")
        config.setRoot(value);
    else if (directive == "index")
        config.setIndex(value);
    else if (directive == "client_max_body_size") {
        string number = value;
        unsigned long long multiplier = 1;

        char suffix = number[number.size() - 1];

        if (suffix == 'K' || suffix == 'k') {
            multiplier = 1024ULL;
            number.erase(number.size() - 1);
        }
        else if (suffix == 'M' || suffix == 'm') {
            multiplier = 1024ULL * 1024ULL;
            number.erase(number.size() - 1);
        }
        else if (suffix == 'G' || suffix == 'g') {
            multiplier = 1024ULL * 1024ULL * 1024ULL;
            number.erase(number.size() - 1);
        }

        if (number.empty())
            return -1;

        for (size_t i = 0; i < number.size(); ++i) {
            if (!isdigit(static_cast<unsigned char>(number[i])))
                return -1;
        }

        char *end;
        unsigned long long size = strtoull(number.c_str(), &end, 10);

        if (*end != '\0' || size == 0 ||
            size > static_cast<unsigned long long>(numeric_limits<size_t>::max()) / multiplier)
            return -1;

        size *= multiplier;

        config.setClientMaxBodySize(static_cast<size_t>(size));
    }
    else
        return -1;

    return 0;
}

/* Parse configuration file to fill vector<Config> in Server */
int ConfigParser::parseConfig(const string &filename, Server &server)
{
    string content;

    if (readConfigFile(filename, content) < 0)
        return -1;

    vector<string> tokens = tokenize(content);

    if (tokens.empty())
        return -1;

    size_t pos = 0;

    while (pos < tokens.size())
    {
        /* Each block must start with server */
        if (tokens[pos] != "server") {
            cerr << "Error: expected 'server' at token " << pos << endl;
            return -1;
        }

        if (pos + 1 >= tokens.size() || tokens[pos + 1] != "{")
            return -1;

        Config config;
        bool serverClosed = false;

        pos += 2;

        /* Parse current server block */
        while (pos < tokens.size())
        {
            if (tokens[pos] == "}") {
                serverClosed = true;
                pos++;
                break;
            }

            /* Parse location */
            if (tokens[pos] == "location") {
                LocationConfig location;

                if (parse_location(location, tokens, pos) < 0) {
                    cerr << "Error: can't parse location at token "
                         << pos << endl;
                    return -1;
                }

                config.addLocation(location);
                continue;
            }

            /* Parse server directive */
            if (parse_directive(config, tokens, pos) < 0) {
                cerr << "Error: can't parse directive: "
                     << tokens[pos] << endl;
                return -1;
            }

            pos += 3;
        }

        if (!serverClosed) {
            cerr << "Error: missing closing server brace" << endl;
            return -1;
        }

        /* Add parsed virtual server */
        server.addConfig(config);
    }

    if (server.getConfigs().empty())
        return -1;

    return 0;
}
