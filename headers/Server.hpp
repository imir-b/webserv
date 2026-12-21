
#pragma once

#include <poll.h>

#include <vector>
#include <map>
#include <sstream>
#include <cstdlib>
#include <climits>
#include <cctype>
#include <fstream>
#include <algorithm>

#include <sys/types.h>

#include "CGIprocess.hpp"
#include "CGIhandler.hpp"
#include "Client.hpp"
#include "Config.hpp"
#include "RequestParser.hpp"
#include "RequestHandler.hpp"

using namespace std;

struct ListeningSocket
{
    int fd;
    string host;
    int port;
};

class Server
{
private:
    vector<ListeningSocket> serverSockets;

    map<int, ListeningSocket> clientListeners;

    vector<struct pollfd> fds;

    map<int, Client> clients;

    // Un processus CGI par PID
    map<pid_t, CGIprocess *> cgiProcesses;

    // FD d'un pipe -> PID du CGI correspondant
    map<int, pid_t> cgiPipeToPid;

    // Client FD -> PID du CGI correspondant
    map<int, pid_t> cgiClientToPid;

    vector<Config> configs;

    RequestParser requestParser;

    RequestHandler requestHandler;

    CGIhandler cgiHandler;

    /* CGI management */

    int startCGI(Client &client, const Config &config);

    void processCGIStdinEvent(size_t index);
    void processCGIStdoutEvent(size_t index);

    void checkCGIProcesses();

    void finishCGI(pid_t pid);

    void removePollFd(int fd);

    void cancelClientCGI(int clientFd);

    void addCGIPollFd(int fd, short events);

    int findClientPollFd(int clientFd) const;

public:
    Server();
    ~Server();

	Server(const Server &other);
	Server &operator=(const Server &other);

    void addConfig(const Config &config);

    const vector<Config> &getConfigs() const;

    const Config &selectConfig(
        const Request &request,
        int clientFd
    ) const;

    int setup();

    int setupSocket(const string &host, int port);

    int setupSockets();

    int run();

    int processEvents();

    bool processClientEvent(size_t index);

    bool processClientRead(
        size_t index,
        Client &client,
        bool &peerClosed
    );

    bool processClientWrite(size_t index, Client &client);

    bool processClientRequest(
        size_t index,
        Client &client,
        bool peerClosed
    );

    int processNewConnections(int listeningFd);

    int acceptClient(int listeningFd);

    bool isListeningSocket(int fd) const;

    int handleClient(Client &client);

    int processRequest(Client &client);

    int sendResponse(Client &client);

    int sendErrorBadRequest(Client &client);

    void removeClient(size_t index);

	void checkClientTimeouts(time_t timeoutSeconds);
};
