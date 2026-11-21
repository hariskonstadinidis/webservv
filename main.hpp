/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   main.hpp                                           :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: hariskon <hariskonstadinidis@gmail.com>    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/11/13 16:16:00 by hkonstan          #+#    #+#             */
/*   Updated: 2026/11/21 15:48:25 by hariskon         ###   ########.fr       */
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

int server(uint32_t flags, int fd, int poll_fd, std::unordered_map<int, Client> clients);
int client_(uint32_t flags, int fd, int poll_fd, std::unordered_map<int, Client> clients);