/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   main.hpp                                           :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lpieck <lpieck@student.codam.nl>           +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/11/13 16:16:00 by hkonstan          #+#    #+#             */
/*   Updated: 2026/11/27 16:56:40 by lpieck           ###   ########.fr       */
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

struct Client
{
    std::string requestBuffer;
    std::string responseBuffer;
    size_t      bytesSent = 0;    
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
    client_closed,  // client closed the connection
    recv_failed
};

int server(uint32_t flags, int fd, int poll_fd, std::unordered_map<int, Client> &clients);
int client_(uint32_t flags, int fd, int poll_fd, std::unordered_map<int, Client> &clients);

ReadResult  readRequest(int fd, Client &client);

std::string buildHtmlResponse(const std::string &path);
SendResult  sendResponse(int fd, Client &client);