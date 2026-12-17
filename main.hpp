/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   main.hpp                                           :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: hariskon <hariskonstadinidis@gmail.com>    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/11/13 16:16:00 by hkonstan          #+#    #+#             */
/*   Updated: 2026/12/14 15:17:48 by hariskon         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#pragma once

#include <iostream>
#include <vector>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/epoll.h>
#include <poll.h>
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>
#include <cstring>
#include <csignal>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <chrono>
#include "config.hpp"
#include "listeners.hpp"
#include "request_parser.hpp"
#include "routing.hpp"
// ---- CGI (added) ----
#include "cgi.hpp"
// ---- end CGI ----

struct Client
{
    Request         request;
    RequestParser   parser;
    // ---- CGI (added) ----
    CgiState        cgi;
    // ---- end CGI ----
    std::string requestBuffer;
    std::string responseBuffer;
    size_t      bytesSent = 0;
    std::chrono::steady_clock::time_point lastActivity = std::chrono::steady_clock::now();
    bool        drainAfterSend = false; // response was sent before the full request was read
    bool        draining = false;       // response sent, now discarding input until the client closes
    size_t      bytesDrained = 0;
    const Listener *listener = nullptr; // listener it came in on (its servers are the routing candidates)
    const ServerConfig *server = nullptr;   // chosen at headers_done by the Host header
    const Location     *location = nullptr; // chosen at headers_done by the path (null: none matches)
};

enum class State
{
    run,
    stop
};

enum class SendResult
{
    in_progress,
    finished,
    failed
};

// Outcome of one recv() (I/O only; parsing outcomes live in the parser's stage).
enum class ReadResult
{
    received,       // new bytes were appended to the request buffer
    client_closed,  // client closed the connection
    recv_failed
};

int server(uint32_t flags, const Listener *listener, int poll_fd, std::unordered_map<int, Client> &clients);
int client_(uint32_t flags, int fd, int poll_fd, std::unordered_map<int, Client> &clients);
void drop_client(int poll_fd, int fd, std::unordered_map<int, Client> &clients);

extern std::unordered_set<int> g_closedThisRound;

ReadResult  readRequest(int fd, Client &client);
bool        drainInput(int fd, Client &client);

void touch(Client &client);
void dropTimedOutClients(int poll_fd, std::unordered_map<int, Client> &clients);

std::string buildHtmlResponse(const std::string &path);
std::string buildErrorResponse(int code, const ErrorPages &pages);
const ErrorPages &errorPagesFor(const Client &client);
std::string buildRedirectResponse(int code, const std::string &target);
SendResult  sendResponse(int fd, Client &client);
