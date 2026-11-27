/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   client.cpp                                         :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lpieck <lpieck@student.codam.nl>           +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/11/21 15:15:10 by hariskon          #+#    #+#             */
/*   Updated: 2026/11/27 18:54:27 by lpieck           ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "main.hpp"


static void drop_client(int poll_fd, int fd, std::unordered_map<int, Client> &clients)
{
    epoll_ctl(poll_fd, EPOLL_CTL_DEL, fd, nullptr);
    close(fd);
    clients.erase(fd);
}

static bool wait_until_writable(int poll_fd, int fd)
{
    epoll_event event{};
    event.events = EPOLLOUT;
    event.data.fd = fd;

    if (epoll_ctl(poll_fd, EPOLL_CTL_MOD, fd, &event) == -1)
    {
        std::cerr << "epoll mod failed: " << strerror(errno) << "\n";
        return false;
    }
    return true;
}

int client_ (uint32_t flags, int fd, int poll_fd, std::unordered_map<int, Client> &clients)
{
    if (flags & (EPOLLERR | EPOLLHUP))
    {
        drop_client(poll_fd, fd, clients);
        return 1;
    }
    if (flags & EPOLLIN)
    {
        ReadResult result = readRequest(fd, clients[fd]);

        if (result == ReadResult::incomplete)
            return 1;

        if (result != ReadResult::complete) //possible more error handling in this block?
        {
            // TODO: send a 431 error page when the result is too_large
            drop_client(poll_fd, fd, clients);
            return 1;
        }

        // in this block we should parse and find out what the response should be
        clients[fd].responseBuffer = buildHtmlResponse("sockets-and-epoll.html");

        if (!wait_until_writable(poll_fd, fd))
            drop_client(poll_fd, fd, clients);
        return 1;
    }
    else if (flags & EPOLLOUT)
    {
        SendResult result = sendResponse(fd, clients[fd]);

        if (result == SendResult::finished || result == SendResult::failed)
            drop_client(poll_fd, fd, clients);
    }
    return 1;
}