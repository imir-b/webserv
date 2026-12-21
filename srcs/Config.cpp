
/* HPP headers */
#include "../headers/Config.hpp"
#include "../headers/Main.hpp"

/* Constructor */
Config::Config() : listen(PORT), serverName("localhost"), root("./www"), index("index.html"), clientMaxBodySize(DEFAULT_MAX_BODY_SIZE) {}

Config::~Config() {}

Config::Config(const Config &other)
	: listen(other.listen),
	  host(other.host),
	  serverName(other.serverName),
	  root(other.root),
	  index(other.index),
	  clientMaxBodySize(other.clientMaxBodySize),
	  locations(other.locations) {}

Config &Config::operator=(const Config &other) {
	if (this != &other) {
		listen = other.listen;
		host = other.host;
		serverName = other.serverName;
		root = other.root;
		index = other.index;
		clientMaxBodySize = other.clientMaxBodySize;
		locations = other.locations;
	}
	return *this;
}

/* Ostream */

ostream &operator<<(ostream &os, const Config &config) {
    os << "Config {" << endl;
    os << "    Listen: " << config.getListen() << endl;
    os << "    Host: " << config.getHost() << endl;
    os << "    ServerName: " << config.getServerName() << endl;
    os << "    Root: " << config.getRoot() << endl;
    os << "    Index: " << config.getIndex() << endl;
    os << "    ClientMaxBodySize: " << config.getClientMaxBodySize() << endl;

    os << "    Locations: [" << endl;

    const vector<LocationConfig> &locations = config.getLocations();

    for (size_t i = 0; i < locations.size(); ++i)
    {
        os << "        Location " << i + 1 << ":" << endl;
        os << locations[i] << endl;
    }

    os << "    ]" << endl;
    os << "}";

    return os;
}

/* Setters */
void Config::setListen(int port) {
    listen = port;
}

void Config::setHost(const string &addr) {
    host = addr;
}

void Config::setServerName(const string &name) {
    serverName = name;
}

void Config::setRoot(const string &value) {
    root = value;
}

void Config::setIndex(const string &value) {
    index = value;
}

void Config::setClientMaxBodySize(size_t size) {
    clientMaxBodySize = size;
}

void Config::addLocation(const LocationConfig &location) {
    locations.push_back(location);
}

/* Getters */
int Config::getListen() const {
    return listen;
}

const string Config::getHost() const {
    return host;
}

const string Config::getServerName() const {
    return serverName;
}

const string Config::getRoot() const {
    return root;
}

const string Config::getIndex() const {
    return index;
}

size_t Config::getClientMaxBodySize() const {
    return clientMaxBodySize;
}

const vector<LocationConfig> &Config::getLocations() const {
    return locations;
}
