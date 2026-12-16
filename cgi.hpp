#pragma once                        // paste this header in only once per .cpp
#include <string>                   // std::string
#include <unordered_map>            // std::unordered_map (the server's client table)
#include <chrono>                   // std::chrono::steady_clock (for the timeout)
#include <sys/types.h>              // pid_t, the type fork() returns
#include <vector>                   // std::vector (the server's listeners)
#include "config.hpp"               // Location (holds the `cgi` map from the config)
#include "listeners.hpp"            // Listener (address + servers of a listening socket)

struct Client;                      // defined in main.hpp, which includes this file first; references only need the name

// CGI state per client; -1 / 0 / empty means "not in use", so cleanup is always safe
struct CgiState
{
    pid_t       pid = -1;           // child process running the script (-1 = no CGI running)
    int         inFd = -1;          // our end of the pipe into the script's stdin, we write the body here
    int         outFd = -1;         // our end of the pipe from the script's stdout, we read the output here
    size_t      bodySent = 0;       // bytes of the body already written (the pipe takes it in pieces)
    std::string output;             // everything the script printed so far
    std::chrono::steady_clock::time_point start;    // when the script started, the timeout counts from here
};

// client.cpp, after routing: false = not CGI (serve normally), true = CGI took the request over (caller just returns)
bool tryCgi(Client &client, int clientFd, int poll_fd, std::unordered_map<int, Client> &clients,
            const Location &loc, const std::string &script, const std::string &host, int port);
// client.cpp, before the POST checks: true when the path is a script this location runs through CGI
bool isCgi(const Location *loc, const std::string &path);
// client.cpp, request done: builds the script path from the routed location and calls tryCgi
bool cgiRequest(Client &client, int clientFd, int poll_fd, std::unordered_map<int, Client> &clients);
// main.cpp dispatch: client fd that owns pipe `fd`, or -1 when `fd` is not a CGI pipe
int  cgiOwner(int fd);
// main.cpp dispatch: handles one epoll event on a CGI pipe
void cgiEvent(int fd, int poll_fd, std::unordered_map<int, Client> &clients);
// main.cpp, every loop iteration: answers 504 for scripts running longer than the timeout
void checkCgiTimeouts(int poll_fd, std::unordered_map<int, Client> &clients);
// drop_client + shutdown: closes the pipes, kills + reaps the child, resets the state; safe to call twice
void stopCgi(CgiState &cgi, int poll_fd);
