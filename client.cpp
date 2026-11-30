/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   client.cpp                                         :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lpieck <lpieck@student.codam.nl>           +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/11/21 15:15:10 by hariskon          #+#    #+#             */
/*   Updated: 2026/11/30 17:16:40 by lpieck           ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "main.hpp"


void drop_client(int poll_fd, int fd, std::unordered_map<int, Client> &clients)
{
    epoll_ctl(poll_fd, EPOLL_CTL_DEL, fd, nullptr);
    close(fd);
    clients.erase(fd);
}

// Switches which events epoll reports for fd (EPOLLIN or EPOLLOUT).
static bool set_events(int poll_fd, int fd, uint32_t events)
{
    epoll_event event{};
    event.events = events;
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
    Client &client = clients[fd];

    if (flags & (EPOLLERR | EPOLLHUP))
    {
        drop_client(poll_fd, fd, clients);
        return 1;
    }

    // a draining client has a fixed deadline, so activity does not extend it
    if (!client.draining)
        touch(client);

    if (flags & EPOLLIN)
    {
        if (client.draining)
        {
            if (!drainInput(fd, client))
                drop_client(poll_fd, fd, clients);
            return 1;
        }

        ReadResult result = readRequest(fd, client);

        if (result == ReadResult::incomplete)
            return 1;

        if (result == ReadResult::too_large)
        {
            // the client may still be sending headers, so drain after the response
            client.responseBuffer = buildErrorResponse(431);
            client.drainAfterSend = true;
            if (!set_events(poll_fd, fd, EPOLLOUT))
                drop_client(poll_fd, fd, clients);
            return 1;
        }

        if (result != ReadResult::complete) // client_closed / recv_failed: nobody to answer
        {
            drop_client(poll_fd, fd, clients);
            return 1;
        }

        // in this block we should parse and find out what the response should be
        client.responseBuffer = buildHtmlResponse("sockets-and-epoll.html");

        if (!set_events(poll_fd, fd, EPOLLOUT))
            drop_client(poll_fd, fd, clients);
        return 1;
    }
    else if (flags & EPOLLOUT)
    {
        SendResult result = sendResponse(fd, client);

        if (result == SendResult::in_progress)
            return 1;

        if (result == SendResult::failed || !client.drainAfterSend)
        {
            drop_client(poll_fd, fd, clients);
            return 1;
        }

        // response is out, but unread input may remain: drain until the client closes
        client.draining = true;
        touch(client);  // starts the drain deadline
        if (!set_events(poll_fd, fd, EPOLLIN))
            drop_client(poll_fd, fd, clients);
    }
    return 1;
}