#include "listeners.hpp"

#include <iostream>
#include <cerrno>
#include <cstring>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <netdb.h>

bool setupFd(int fd)
{
    return fcntl(fd, F_SETFL, O_NONBLOCK) != -1
        && fcntl(fd, F_SETFD, FD_CLOEXEC) != -1;
}

// socket -> setsockopt(SO_REUSEADDR) -> bind -> listen on host:port.
// Returns the fd, or -1 after printing the reason.
static int createListener(const std::string &host, int port)
{
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE | AI_NUMERICHOST | AI_NUMERICSERV;

    std::string where = host + ":" + std::to_string(port);
    addrinfo *result = nullptr;
    int status = getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &result);
    if (status != 0)
    {
        std::cerr << "getaddrinfo " << where << ": " << gai_strerror(status) << "\n";
        return -1;
    }

    int fd = socket(result->ai_family, result->ai_socktype, result->ai_protocol);
    if (fd == -1)
    {
        std::cerr << "socket " << where << ": " << strerror(errno) << "\n";
        freeaddrinfo(result);
        return -1;
    }

    if (!setupFd(fd))
    {
        std::cerr << "fcntl " << where << ": " << strerror(errno) << "\n";
        close(fd);
        freeaddrinfo(result);
        return -1;
    }

    // lets a restarted server bind while old connections are still in TIME_WAIT
    int yes = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) == -1
        || bind(fd, result->ai_addr, result->ai_addrlen) == -1
        || listen(fd, SOMAXCONN) == -1)
    {
        std::cerr << "listen on " << where << ": " << strerror(errno) << "\n";
        close(fd);
        freeaddrinfo(result);
        return -1;
    }
    freeaddrinfo(result);
    std::cout << "listening on " << where << "\n";
    return fd;
}

void closeListeners(std::vector<Listener> &listeners)
{
    for (Listener &listener : listeners)
        if (listener.fd != -1)
            close(listener.fd);
    listeners.clear();
}

// One socket per unique host:port; servers sharing it are attached in file order,
// so the first one is the default. `servers` must outlive `listeners`.
bool openListeners(const std::vector<ServerConfig> &servers, std::vector<Listener> &listeners)
{
    for (const ServerConfig &server : servers)
    {
        for (const auto &listen : server.listens)
        {
            Listener *existing = nullptr;
            for (Listener &listener : listeners)
                if (listener.host == listen.first && listener.port == listen.second)
                    existing = &listener;
            if (existing)
            {
                existing->servers.push_back(&server);
                continue;
            }
            Listener listener;
            listener.host = listen.first;
            listener.port = listen.second;
            listener.servers.push_back(&server);
            listeners.push_back(listener);
        }
    }

    for (Listener &listener : listeners)
    {
        listener.fd = createListener(listener.host, listener.port);
        if (listener.fd == -1)
        {
            closeListeners(listeners);
            return false;
        }
    }
    return true;
}

const Listener *findListener(const std::vector<Listener> &listeners, int fd)
{
    for (const Listener &listener : listeners)
        if (listener.fd == fd)
            return &listener;
    return nullptr;
}
