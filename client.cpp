/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   client.cpp                                         :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: hariskon <hariskonstadinidis@gmail.com>    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/11/21 15:15:10 by hariskon          #+#    #+#             */
/*   Updated: 2026/12/08 14:15:48 by hariskon         ###   ########.fr       */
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

        ReadResult read = readRequest(fd, client);
        if (read != ReadResult::received)
        {
            drop_client(poll_fd, fd, clients);
            return 1;
        }

        ParseStage stage = parseRequest(client.requestBuffer, client.request, client.parser);

        if (stage == ParseStage::headers_done)
        {
            // ROUTING (TODO): pick the server (Host) and location (path) for this request,
            // answer 405 / redirects here, and set the location's body limit:
            //     client.parser.maxBodySize = location.maxBodySize;
            // until then the parser's default limit (1 MiB) applies
            startBody(client.request, client.parser);
            stage = parseRequest(client.requestBuffer, client.request, client.parser);
        }

        if (stage == ParseStage::failed)
        {
            // bad request (status in request.code); the client may still be sending,
            // so drain after the response
            client.responseBuffer = buildErrorResponse(client.request.code);
            client.drainAfterSend = true;
        }
        else if (stage == ParseStage::done)
        {
            // ROUTING: decide what to serve from the Request (+ config later), e.g. 405 if
            // the method is not allowed for this location. Well-formedness is the parser's
            // job (400); permission is routing's job (405).
            // RESPONSE BUILDER: Request in, response string out (replaces the hardcoded path).
            client.responseBuffer = buildHtmlResponse("sockets-and-epoll.html");
        }
        else
            return 1;                       // request still arriving: wait for more bytes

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