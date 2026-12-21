#pragma once

#include <vector>
#include <string>

#include "config.hpp"

// One listening socket. Several servers can share it (virtual hosts by server_name);
// servers[0] is the default for requests whose Host matches none of them.
struct Listener
{
    int         fd = -1;
    std::string host;
    int         port = 0;
    std::vector<const ServerConfig *> servers;
};

// Opens one listening socket per unique host:port. On failure, closes what it
// opened and returns false. `servers` must outlive `listeners` (they point into it).
bool openListeners(const std::vector<ServerConfig> &servers, std::vector<Listener> &listeners);
void closeListeners(std::vector<Listener> &listeners);
const Listener *findListener(const std::vector<Listener> &listeners, int fd);

// Makes fd non-blocking (O_NONBLOCK) and close-on-exec (FD_CLOEXEC, so CGI children
// never inherit it past execve). Call it on every fd right after it is created.
// Returns false on failure; the caller closes the fd.
bool setupFd(int fd);
