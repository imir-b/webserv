
/* LibC includes */
#include <arpa/inet.h>
#include <sys/wait.h>
#include <unistd.h>

/* C++ Headers */
// #include <cerrno>
#include <csignal>

/* HPP headers */
#include "../headers/CGIhandler.hpp"
#include "../headers/Main.hpp"
#include "../headers/Client.hpp"
#include "../headers/Server.hpp"
#include "../headers/Response.hpp"

/* Constructor */

Server::Server(void) {}

Server::~Server(void)
{
    for (map<pid_t, CGIprocess *>::iterator it =
             cgiProcesses.begin();
         it != cgiProcesses.end(); ++it)
    {
        pid_t pid = it->first;

        kill(pid, SIGKILL);

        waitpid(pid, NULL, 0);

        delete it->second;
    }

    for (size_t i = 0; i < fds.size(); ++i)
        close(fds[i].fd);
}

/**
 * Utils
 */
/* Set the socket to non-blocking */
int set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);

    if (flags < 0) {
        perror("fcntl F_GETFL");
        return -1;
    }

    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        perror("fcntl F_SETFL");
        return -1;
    }

    return 1;
}

/* Add a socket to pollfd */
void add_pollfd(vector<struct pollfd> &fds, int fd)
{
    struct pollfd pfd;

    pfd.fd = fd;
    pfd.events = POLLIN;
    pfd.revents = 0;

    fds.push_back(pfd);
}

/* Receive data from a client and store it in the client read buffer */
int Server::handleClient(Client &client)
{
    char buffer[BUFSIZE];
    int readCount = 0;

    while (readCount < MAX_READS)
    {
        ssize_t bytes = recv(client.getFd(), buffer, sizeof(buffer), 0);

        if (bytes > 0)
        {
            if (!client.appendReadBuffer(buffer, static_cast<size_t>(bytes)))
                return CLIENT_ERROR; // A remplacer plus tard par une gestion HTTP 413 <<<---
            cout << endl << "Read buffer client (fd " << client.getFd() << "): " << endl;
            cout.write(client.getReadBuffer().data(), client.getReadBuffer().size());
            cout << endl;

            ++readCount;
            continue;
        }

        /* All data has been received, client disconnected */
        if (bytes == 0)
        {
            cout << "Client disconnected (fd "
                 << client.getFd() << ")" << endl;

            return CLIENT_DISCONNECTED;
        }

        /* Call interrupted by a signal */
        // if (errno == EINTR)
        //     continue;

        /* All disponible data has been receive */
        // if (errno == EAGAIN || errno == EWOULDBLOCK)
		if (bytes == -1)
			return CLIENT_CONNECTED;

        perror("recv");
        return CLIENT_ERROR;
    }

    return CLIENT_CONNECTED;
}

/* Close and remove a client */
void Server::removeClient(size_t index)
{
    int fd = fds[index].fd;

    cancelClientCGI(fd);

    close(fd);

    clientListeners.erase(fd);
    clients.erase(fd);

    fds.erase(fds.begin() + index);
}

bool Server::isListeningSocket(int fd) const
{
    for (size_t i = 0; i < serverSockets.size(); i++) {
        if (serverSockets[i].fd == fd)
            return true;
    }

    return false;
}

/* Accept a new connection */
int Server::acceptClient(int listeningFd) {
    int clientSocket = accept(listeningFd, NULL, NULL);

    if (clientSocket < 0) {
        // if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
        //     return 0;

        perror("accept");
        return -1;
    }

    if (set_nonblocking(clientSocket) < 0) {
        close(clientSocket);
        return -1;
    }

    bool found = false;

    for (size_t i = 0; i < serverSockets.size(); i++) {
        if (serverSockets[i].fd == listeningFd) {
            clientListeners[clientSocket] = serverSockets[i];
            found = true;
            break;
        }
    }

    if (!found) {
        close(clientSocket);
        return -1;
    }

    clients.insert(make_pair(clientSocket, Client(clientSocket)));

    add_pollfd(fds, clientSocket);

    cout << "Accepted a new connection (fd "
         << clientSocket << ")." << endl;

    return 0;
}

/* Accept new connections after processing existing clients */
int Server::processNewConnections(int listeningFd) {
    while (true) {
        int ret = acceptClient(listeningFd);

        if (ret < 0)
            return -1;

        if (ret == 0)
            break;
    }

    return 0;
}

/* Prepare a 400 Bad Request response */
int Server::sendErrorBadRequest(Client &client)
{
    Response response;

    response.setStatusCode(HTTP_BAD_REQUEST);
    response.setHeader("Content-Type", "text/plain");
    response.setHeader("Connection", "close");
    response.setBody("400 Bad Request\n");

    if (!client.appendWriteBuffer(response.serialize()))
        return -1;
    client.setCloseAfterResponse(true);

    return 0;
}
/* Send the response in writeBuffer to the client socket */
int Server::sendResponse(Client &client)
{
    const int MAX_SENDS = 10;
    int sendCount = 0;

    const string& buffer = client.getWriteBuffer();

    while (client.getBytesSent() < buffer.size() && sendCount < MAX_SENDS) {
        size_t remaining = buffer.size() - client.getBytesSent();

        ssize_t bytes = send(client.getFd(), buffer.data() + client.getBytesSent(), remaining, 0);

        /* Data successfully sent */
        if (bytes > 0) {
            client.addBytesSent(bytes);
            ++sendCount;
            continue;
        }

        /* No progress */
        if (bytes == 0)
            return -1;

        /* Call interrupted by a signal */
        // if (errno == EINTR)
        //     continue;

        /* Socket temporarily unavailable */
        // if (errno == EAGAIN || errno == EWOULDBLOCK)
        //     return 0;

        perror("send");
        return -1;
    }

    /* Entire response has been sent */
    if (client.getBytesSent() == buffer.size())
        client.clearWriteBuffer();

    return 0;
}

/* Parse and process the client's HTTP request */

bool Server::processClientRequest(
    size_t index,
    Client &client,
    bool peerClosed
)
{
    while (!client.getReadBuffer().empty())
    {
        size_t consumed = 0;
        size_t maxBodySize = MAX_READ_BUFFER_SIZE - MAX_HEADER_SIZE;

        map<int, ListeningSocket>::const_iterator listener =
            clientListeners.find(client.getFd());

        if (listener != clientListeners.end())
        {
            for (size_t i = 0; i < configs.size(); ++i)
            {
                if (configs[i].getHost() == listener->second.host &&
                    configs[i].getListen() == listener->second.port)
                {
                    maxBodySize = configs[i].getClientMaxBodySize();
                    break;
                }
            }
        }

        int ret = requestParser.parse(
            client.getReadBuffer(),
            client.getRequest(),
            consumed,
            maxBodySize
        );

        if (ret == INCOMPLETE_REQUEST)
        {
            if (peerClosed)
            {
                if (sendErrorBadRequest(client) < 0)
                {
                    removeClient(index);
                    return true;
                }

                fds[index].events |= POLLOUT;
            }

            break;
        }

        if (ret == INVALID_REQUEST || consumed == 0)
        {
            int sendResult;

            if (client.getRequest().getStatus() == 413)
            {
                Response response;
                response.setStatusCode(HTTP_PAYLOAD_TOO_LARGE);
                response.setHeader("Content-Type", "text/plain");
                response.setHeader("Connection", "close");
                response.setBody("413 Content Too Large\n");
                sendResult = client.appendWriteBuffer(response.serialize()) ? 0 : -1;
                client.setCloseAfterResponse(true);
            }
            else if (client.getRequest().getStatus() == 414)
            {
                Response response;
                response.setStatusCode(HTTP_URI_TOO_LONG);
                response.setHeader("Content-Type", "text/plain");
                response.setHeader("Connection", "close");
                response.setBody("414 URI Too Long\n");
                sendResult = client.appendWriteBuffer(response.serialize()) ? 0 : -1;
                client.setCloseAfterResponse(true);
            }
            else
            {
                sendResult = sendErrorBadRequest(client);
            }

            if (sendResult < 0)
            {
                removeClient(index);
                return true;
            }

            fds[index].events |= POLLOUT;
            break;
        }

        const Config &config = selectConfig(
            client.getRequest(),
            client.getFd()
        );

        // Retirer la requête du buffer.
        client.consumeReadBuffer(consumed);

        if (client.getRequest().getBody().size() >
            config.getClientMaxBodySize())
        {
            Response response;
            response.setStatusCode(HTTP_PAYLOAD_TOO_LARGE);
            response.setHeader("Content-Type", "text/plain");
            response.setHeader("Connection", "close");
            response.setBody("413 Content Too Large\n");

            if (!client.appendWriteBuffer(response.serialize()))
            {
                removeClient(index);
                return true;
            }

            client.setCloseAfterResponse(true);
            fds[index].events |= POLLOUT;
            return false;
        }

        // Vérifier si c'est un CGI.
        if (requestHandler.isCGI(client.getRequest(), config))
        {
            if (startCGI(client, config) < 0)
            {
                Response response;

                response.setStatusCode(HTTP_INTERNAL_SERVER_ERROR);
                response.setHeader("Content-Type", "text/plain");
                response.setHeader("Connection", "close");
                response.setBody("500 CGI startup failed\n");

                client.appendWriteBuffer(response.serialize());
                client.setCloseAfterResponse(true);

                fds[index].events |= POLLOUT;
            }

            // Pas de réponse maintenant.
            // Elle sera créée à la fin du CGI.
            return false;
        }

        // Requête HTTP classique.
        Response response = requestHandler.process(
            client.getRequest(),
            config
        );

        bool closeConnection =
            client.getRequest().getHttpVersion() == "HTTP/1.0";

        string connection = client.getRequest().getHeader("connection");
        for (size_t i = 0; i < connection.size(); ++i)
            connection[i] = static_cast<char>(tolower(static_cast<unsigned char>(connection[i])));

        if (connection.find("close") != string::npos)
            closeConnection = true;

        if (closeConnection)
        {
            client.setCloseAfterResponse(true);
            response.setHeader("Connection", "close");
        }
        else
        {
            client.setCloseAfterResponse(false);
            response.setHeader("Connection", "keep-alive");
        }

        if (!client.appendWriteBuffer(response.serialize()))
            return false;

        if (!client.getWriteBuffer().empty())
            fds[index].events |= POLLOUT;

        if (closeConnection)
            break;
    }

    return false;
}

/* Send response data to the client */
bool Server::processClientWrite(size_t index, Client &client)
{
    if (sendResponse(client) < 0) {
        removeClient(index);
        return true;
    }

    /* All response data has been sent */
    if (client.getWriteBuffer().empty()) {
        fds[index].events &= ~POLLOUT;

        if (client.shouldCloseAfterResponse()) {
            removeClient(index);
            return true;
        }
    }

    return false;
}

/* Receive data from an existing client */
bool Server::processClientRead(size_t index, Client &client, bool &peerClosed)
{
    cout << "Entering processClientRead - fd " << client.getFd() << endl; // debug <<<---
    int ret = handleClient(client);

    if (ret == CLIENT_ERROR) {
        removeClient(index);
        return true;
    }

    /* Client has closed its sending side */
    if (ret == CLIENT_DISCONNECTED || (fds[index].revents & POLLHUP))
        peerClosed = true;

    return processClientRequest(index, client, peerClosed);
}

/* Process existing client socket */
bool Server::processClientEvent(size_t index)
{
    int fd = fds[index].fd;
    short events = fds[index].revents;

    map<int, Client>::iterator it = clients.find(fd);

    if (it == clients.end()) {
        removeClient(index);
        return true;
    }

    Client *client = &(it->second);
    bool peerClosed = false;

    /* Client socket: error */
    if (events & (POLLERR | POLLNVAL)) {
        removeClient(index);
        return true;
    }

    /* Client socket: data available or disconnected */
    if (events & (POLLIN | POLLHUP)) {
        cout << "request catch" << endl; // debug <<<---
        if (processClientRead(index, *client, peerClosed))
            return true;
    }

    /* Client socket: data can be sent */
    if (events & POLLOUT) {
        cout << "response send" << endl; // debug <<<---
        if (processClientWrite(index, *client))
            return true;
    }

    /* Client socket: disconnected */
    if (peerClosed && client->getWriteBuffer().empty()) {
        removeClient(index);
        return true;
    }

    return false;
}

/* Process events reported by poll */
int Server::processEvents(void)
{
    vector<int> listeningSockets;

    size_t i = 0;

    while (i < fds.size())
    {
        int fd = fds[i].fd;
        short events = fds[i].revents;

        if (isListeningSocket(fd))
        {
            if (events & (POLLERR | POLLHUP | POLLNVAL))
            {
                cerr << "Listening socket error" << endl;
                return -1;
            }

            if (events & POLLIN)
                listeningSockets.push_back(fd);

            ++i;
            continue;
        }

        // Pipe CGI
        if (cgiPipeToPid.find(fd) != cgiPipeToPid.end())
        {
            map<int, pid_t>::iterator pipeIt =
                cgiPipeToPid.find(fd);

            pid_t pid = pipeIt->second;

            CGIprocess *cgi = cgiProcesses[pid];

            if (fd == cgi->getStdinFd())
            {
                if (events & (POLLOUT | POLLERR | POLLHUP))
                    processCGIStdinEvent(i);
            }
            else if (fd == cgi->getStdoutFd())
            {
                if (events & (POLLIN | POLLHUP | POLLERR))
                    processCGIStdoutEvent(i);
            }

            // Le traitement peut avoir supprimé le FD.
            if (i < fds.size() && fds[i].fd == fd)
                ++i;

            continue;
        }

        // Socket client
        if (processClientEvent(i))
            continue;

        ++i;
    }

    // Nouvelles connexions
    for (size_t j = 0; j < listeningSockets.size(); ++j)
    {
        if (processNewConnections(listeningSockets[j]) < 0)
            return -1;
    }

    return 0;
}

void Server::addCGIPollFd(int fd, short events)
{
    struct pollfd pfd;

    pfd.fd = fd;
    pfd.events = events;
    pfd.revents = 0;

    fds.push_back(pfd);
}

void Server::removePollFd(int fd)
{
    for (size_t i = 0; i < fds.size(); ++i)
    {
        if (fds[i].fd == fd)
        {
            fds.erase(fds.begin() + i);
            return;
        }
    }
}

int Server::findClientPollFd(int clientFd) const
{
    for (size_t i = 0; i < fds.size(); ++i)
    {
        if (fds[i].fd == clientFd)
            return static_cast<int>(i);
    }

    return -1;
}



int Server::startCGI(Client &client, const Config &config)
{
    int clientFd = client.getFd();

    // Un seul CGI par client
    if (cgiClientToPid.find(clientFd) != cgiClientToPid.end())
        return -1;

    CGIprocess *cgi = cgiHandler.startCGI(
        client.getRequest(),
        config,
        clientFd
    );

    if (cgi == NULL)
        return -1;

    pid_t pid = cgi->getPid();

    cgiProcesses[pid] = cgi;

    cgiClientToPid[clientFd] = pid;

    // Le pipe stdin peut être absent si le body est vide.
    if (cgi->getStdinFd() != -1) {
        cgiPipeToPid[cgi->getStdinFd()] = pid;
        addCGIPollFd(cgi->getStdinFd(), POLLOUT);
    }

    // Le pipe stdout est toujours surveillé.
    cgiPipeToPid[cgi->getStdoutFd()] = pid;

    addCGIPollFd(cgi->getStdoutFd(), POLLIN);

    // Une seule requête par connexion :
    // on arrête de surveiller les nouvelles données.
    int clientIndex = findClientPollFd(clientFd);

    if (clientIndex != -1)
        fds[clientIndex].events &= ~POLLIN;

    cout << "Started CGI process PID: " << pid << endl;

    return 0;
}


void Server::processCGIStdinEvent(size_t index)
{
    int fd = fds[index].fd;

    map<int, pid_t>::iterator mapIt =
        cgiPipeToPid.find(fd);

    if (mapIt == cgiPipeToPid.end())
    {
        removePollFd(fd);
        return;
    }

    pid_t pid = mapIt->second;

    map<pid_t, CGIprocess *>::iterator it =
        cgiProcesses.find(pid);

    if (it == cgiProcesses.end())
    {
        cgiPipeToPid.erase(mapIt);
        removePollFd(fd);
        close(fd);
        return;
    }

    CGIprocess *cgi = it->second;

    const string &body = cgi->getInputBuffer();

    size_t offset = cgi->getInputOffset();

    if (offset >= body.size())
    {
        cgi->closeStdin();

        cgiPipeToPid.erase(mapIt);
        removePollFd(fd);

        return;
    }

    ssize_t bytes = write(fd, body.data() + offset, body.size() - offset);

    if (bytes > 0)
    {
        cgi->advanceInputOffset(static_cast<size_t>(bytes));

        if (cgi->getInputOffset() >= body.size()) {
            cgi->closeStdin();

            cgiPipeToPid.erase(fd);
            removePollFd(fd);
        }

        return;
    }

    if (bytes == -1) {
        // if (errno == EINTR)
        //     return;

        // if (errno == EAGAIN || errno == EWOULDBLOCK)
        //     return;

        // EPIPE ou autre erreur d'écriture.
        cgi->closeStdin();

        cgiPipeToPid.erase(fd);
        removePollFd(fd);
    }
}


void Server::processCGIStdoutEvent(size_t index)
{
    int fd = fds[index].fd;

    map<int, pid_t>::iterator mapIt =
        cgiPipeToPid.find(fd);

    if (mapIt == cgiPipeToPid.end())
    {
        removePollFd(fd);
        return;
    }

    pid_t pid = mapIt->second;

    map<pid_t, CGIprocess *>::iterator it =
        cgiProcesses.find(pid);

    if (it == cgiProcesses.end())
    {
        cgiPipeToPid.erase(mapIt);
        removePollFd(fd);
        close(fd);
        return;
    }

    CGIprocess *cgi = it->second;

    char buffer[4096];

    while (true) {
        ssize_t bytes = read(fd, buffer, sizeof(buffer));

        if (bytes > 0) {
            cgi->appendOutput(buffer,static_cast<size_t>(bytes));
            continue;
        }

        if (bytes == 0) {
            cgi->closeStdout();
            cgiPipeToPid.erase(fd);
            removePollFd(fd);
            return;
        }

        if (bytes == -1) {
            // if (errno == EINTR)
            //     continue;
            //
            // if (errno == EAGAIN || errno == EWOULDBLOCK)
            //     return;

            cgi->closeStdout();

            cgiPipeToPid.erase(fd);
            removePollFd(fd);

            return;
        }
    }
}


void Server::finishCGI(pid_t pid)
{
    map<pid_t, CGIprocess *>::iterator it =
        cgiProcesses.find(pid);

    if (it == cgiProcesses.end())
        return;

    CGIprocess *cgi = it->second;

    int clientFd = cgi->getClientFd();

    Response response;

    if (cgi->isTimedOut())
    {
        response.setStatusCode(HTTP_GATEWAY_TIMEOUT);
        response.setHeader("Content-Type", "text/plain");
        response.setBody("504 Gateway Timeout\n");
    }
    else if (cgi->getExitStatus() == -1 ||
             !WIFEXITED(cgi->getExitStatus()) ||
             WEXITSTATUS(cgi->getExitStatus()) != 0)
    {
        response.setStatusCode(HTTP_INTERNAL_SERVER_ERROR);
        response.setHeader("Content-Type", "text/plain");
        response.setBody("500 CGI execution failed\n");
    }
    else
    {
        response = cgiHandler.parseCGIoutput(
            cgi->getOutputBuffer()
        );
    }

    response.setHeader("Connection", "close");

    // Le client peut avoir été déconnecté pendant le CGI.
    map<int, Client>::iterator clientIt =
        clients.find(clientFd);

    if (clientFd != -1 && clientIt != clients.end())
    {
        Client &client = clientIt->second;

        if (client.appendWriteBuffer(response.serialize()))
        {
            client.setCloseAfterResponse(true);

            int clientIndex = findClientPollFd(clientFd);

            if (clientIndex != -1)
                fds[clientIndex].events |= POLLOUT;
        }
        else
        {
            // Le buffer du client ne peut pas recevoir la réponse.
            int clientIndex = findClientPollFd(clientFd);

            if (clientIndex != -1)
                removeClient(static_cast<size_t>(clientIndex));
        }
    }

    cgiClientToPid.erase(clientFd);

    // Nettoyage des éventuels descripteurs encore ouverts.
    int stdinFd = cgi->getStdinFd();
    int stdoutFd = cgi->getStdoutFd();

    if (stdinFd != -1)
    {
        cgiPipeToPid.erase(stdinFd);
        removePollFd(stdinFd);
    }

    if (stdoutFd != -1)
    {
        cgiPipeToPid.erase(stdoutFd);
        removePollFd(stdoutFd);
    }

    delete cgi;

    cgiProcesses.erase(it);

    cout << "CGI finished PID: " << pid << endl;
}

void Server::checkCGIProcesses()
{
    for (map<pid_t, CGIprocess *>::iterator it =
             cgiProcesses.begin();
         it != cgiProcesses.end(); )
    {
        CGIprocess *cgi = it->second;
        pid_t pid = it->first;

        // Timeout
        if (!cgi->isChildExited() &&
            !cgi->isTimedOut() &&
            cgi->hasTimedOut())
        {
            cout << "CGI timeout PID: " << pid << endl;

            cgi->setTimedOut(true);

            kill(pid, SIGKILL);
        }

        // Récupération non bloquante du processus.
        if (!cgi->isChildExited())
        {
            int status = 0;

            pid_t ret = waitpid(pid, &status, WNOHANG);

            if (ret == pid)
            {
                cgi->setChildExited(true);
                cgi->setExitStatus(status);
            }
            // else if (ret == -1 && errno == ECHILD)
            else if (ret == -1)
            {
                cgi->setChildExited(true);
                cgi->setExitStatus(-1);
            }
        }

        if (cgi->isChildExited() && cgi->isStdoutClosed())
        {
            ++it;

            finishCGI(pid);
            continue;
        }

        ++it;
    }
}

void Server::cancelClientCGI(int clientFd)
{
    map<int, pid_t>::iterator it =
        cgiClientToPid.find(clientFd);

    if (it == cgiClientToPid.end())
        return;

    pid_t pid = it->second;

    map<pid_t, CGIprocess *>::iterator cgiIt =
        cgiProcesses.find(pid);

    if (cgiIt != cgiProcesses.end())
    {
        // Le CGI continue, mais ne doit plus répondre à ce client.
        cgiIt->second->setClientFd(-1);
    }

    cgiClientToPid.erase(it);
}

/* Main event loop */
int Server::run(void)
{
    int status = 0;

    for (size_t i = 0; i < serverSockets.size(); ++i)
        add_pollfd(fds, serverSockets[i].fd);

    while (true)
    {
        int ret = poll(
            &fds[0],
            fds.size(),
            250
        );

        if (ret < 0)
        {
            // if (errno == EINTR)
            //     continue;

            perror("poll");
            status = 1;
            break;
        }

        if (processEvents() < 0)
        {
            status = 1;
            break;
        }

        // Vérification des CGI, même sans événement poll.
        checkCGIProcesses();
    }

    return status;
}

int Server::setupSocket(const string &host, int port) {
    int sock = socket(AF_INET, SOCK_STREAM, 0);

    if (sock < 0) {
        perror("socket");
        return -1;
    }

    int opt = 1;
    if (setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("setsockopt");
        close(sock);
        return -1;
    }

    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);

    if (inet_pton(AF_INET, host.c_str(), &address.sin_addr) != 1) {
        cerr << "Invalid IP address: " << host << endl;
        close(sock);
        return -1;
    }

    if (bind(sock, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("bind");
        close(sock);
        return -1;
    }

    if (listen(sock, BACKLOG) < 0) {
        perror("listen");
        close(sock);
        return -1;
    }

    if (set_nonblocking(sock) < 0) {
        close(sock);
        return -1;
    }

    return sock;
}

int Server::setupSockets(void) {
    for (size_t i = 0; i < configs.size(); i++) {
        bool alreadyExists = false;

        for (size_t j = 0; j < serverSockets.size(); j++) {
            if (serverSockets[j].host == configs[i].getHost()
                && serverSockets[j].port == configs[i].getListen()) {
                alreadyExists = true;
                break;
            }
        }

        if (alreadyExists)
            continue;

        int sock = setupSocket(configs[i].getHost(), configs[i].getListen());

        if (sock < 0)
            return -1;

        int flags = fcntl(sock, F_GETFD);

        if (flags != -1)
            fcntl(sock, F_SETFD, flags | FD_CLOEXEC);

        ListeningSocket listening;

        listening.fd = sock;
        listening.host = configs[i].getHost();
        listening.port = configs[i].getListen();

        serverSockets.push_back(listening);
    }

    return 0;
}

void Server::addConfig(const Config &config) {
    configs.push_back(config);
}

const vector<Config> &Server::getConfigs() const {
    return configs;
}

const Config &Server::selectConfig(const Request &request, int clientFd) const {
    map<int, ListeningSocket>::const_iterator it;
    it = clientListeners.find(clientFd);

    if (configs.empty())
        throw runtime_error("No server configuration available");

    if (it == clientListeners.end())
        return configs[0];

    const ListeningSocket &listening = it->second;
    string host = request.getHeader("Host");

    /* Remove port from HTTP Host */
    size_t colon = host.find(':');

    if (colon != string::npos)
        host.erase(colon);

    /* Search matching virtual host */
    for (size_t i = 0; i < configs.size(); i++) {
        if (configs[i].getHost() == listening.host
            && configs[i].getListen() == listening.port
            && configs[i].getServerName() == host)
            return configs[i];
    }

    /* Return default virtual host */
    for (size_t i = 0; i < configs.size(); i++) {
        if (configs[i].getHost() == listening.host
            && configs[i].getListen() == listening.port)
            return configs[i];
    }

    return configs[0];
}
