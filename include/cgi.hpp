#pragma once                        // paste this header in only once per .cpp
#include <string>                   // std::string
#include <unordered_map>            // std::unordered_map (the server's client table)
#include <chrono>                   // std::chrono::steady_clock (for the timeout)
#include <sys/types.h>              // pid_t, the type fork() returns
#include <vector>                   // std::vector (the server's listeners)
#include "config.hpp"               // Location (holds the `cgi` map from the config)
#include "listeners.hpp"            // Listener (address + servers of a listening socket)

struct Client;                      // defined in main.hpp, which includes this file first; references only need the name

// Per-client CGI state. -1 / 0 / empty mean "not in use", so cleanup is always safe.
struct CgiState
{
    pid_t       pid = -1;           // the script's process (-1 = none running)
    int         inFd = -1;          // we write the request body here (the script's stdin)
    int         outFd = -1;         // we read the script's output here (its stdout)
    size_t      bodySent = 0;       // how much of the body is written so far
    std::string output;             // what the script has printed so far
    std::chrono::steady_clock::time_point start;    // for the timeout
};

// False: not a CGI request, serve it normally. True: CGI took it over (or answered an error).
bool tryCgi(Client &client, int clientFd, int poll_fd, std::unordered_map<int, Client> &clients,
            const Location &loc, const std::string &script, const std::string &host, int port);
// True when the path is a script this location runs through CGI.
bool isCgi(const Location *loc, const std::string &path);
// Called when the request is complete: maps the path to the script and starts it.
bool cgiRequest(Client &client, int clientFd, int poll_fd, std::unordered_map<int, Client> &clients);
// The client that owns pipe `fd`, or -1 if `fd` is not a CGI pipe.
int  cgiOwner(int fd);
// Handles one epoll event on a CGI pipe.
void cgiEvent(int fd, int poll_fd, std::unordered_map<int, Client> &clients);
// Answers 504 for scripts that run too long.
void checkCgiTimeouts(int poll_fd, std::unordered_map<int, Client> &clients);
// Closes the pipes, kills and reaps the script. Safe to call twice.
void stopCgi(CgiState &cgi, int poll_fd);
