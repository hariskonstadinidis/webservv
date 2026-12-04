/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   main.hpp                                           :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: hkonstan <hkonstan@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/11/13 16:16:00 by hkonstan          #+#    #+#             */
/*   Updated: 2026/12/04 14:19:25 by hkonstan         ###   ########.fr       */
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
#include <cstdio>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <chrono>
#include "config.hpp"
#include "listeners.hpp"
#include "parser.hpp"

struct Client
{
    Request         request;
    RequestParser   parser;
    std::string requestBuffer;
    std::string responseBuffer;
    size_t      bytesSent = 0;
    std::chrono::steady_clock::time_point lastActivity = std::chrono::steady_clock::now();
    bool        drainAfterSend = false; // response was sent before the full request was read
    bool        draining = false;       // response sent, now discarding input until the client closes
    size_t      bytesDrained = 0;
    int         listenFd = -1;          // listening socket it came in on (picks the server later)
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

enum class ReadResult
{
    incomplete,     // headers not finished yet, keep reading
    complete,       // "\r\n\r\n" found, headers are in the buffer
    too_large,      // headers exceed the maximum header size
    bad_request,    // malformed request
    client_closed,  // client closed the connection
    recv_failed
};

int server(uint32_t flags, int fd, int poll_fd, std::unordered_map<int, Client> &clients);
int client_(uint32_t flags, int fd, int poll_fd, std::unordered_map<int, Client> &clients);
void drop_client(int poll_fd, int fd, std::unordered_map<int, Client> &clients);

ReadResult  readRequest(int fd, Client &client);
bool        drainInput(int fd, Client &client);

void touch(Client &client);
void dropTimedOutClients(int poll_fd, std::unordered_map<int, Client> &clients);

std::string buildHtmlResponse(const std::string &path);
std::string buildErrorResponse(int code);
SendResult  sendResponse(int fd, Client &client);
