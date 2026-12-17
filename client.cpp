/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   client.cpp                                         :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: hariskon <hariskonstadinidis@gmail.com>    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/11/21 15:15:10 by hariskon          #+#    #+#             */
/*   Updated: 2026/12/14 15:31:37 by hariskon         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "main.hpp"
#include "post_checks.hpp"
#include "upload_handler.hpp"
#include "get_handler.hpp"
#include "delete_handler.hpp"


std::unordered_set<int> g_closedThisRound;

void drop_client(int poll_fd, int fd, std::unordered_map<int, Client> &clients)
{
    // ---- CGI (added) ----
    auto found = clients.find(fd);
    if (found != clients.end())
        stopCgi(found->second.cgi, poll_fd);    // CGI: kill the client's script, close its pipes
    // ---- end CGI ----
    epoll_ctl(poll_fd, EPOLL_CTL_DEL, fd, nullptr);
    close(fd);
    g_closedThisRound.insert(fd);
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

// Runs once the headers are in: routes the request (Host picks the server, the path picks
// the location), then either answers it right away or starts reading the body.
// Returns failed when the request is answered without its body (status in request.code:
// a redirect or an error), otherwise the stage the parser reached in the body.
static ParseStage handleHeaders(Client &client)
{
    const std::string hostHeader = client.request.headers.count("host")
        ? client.request.headers.at("host") : "";
    client.server = findServer(*client.listener, hostHeader);
    client.location = findLocation(*client.server, client.request.gpath);
    client.parser.maxBodySize = client.location ? client.location->maxBodySize
                                                : client.server->maxBodySize;

    // a redirect answers every method; otherwise the location must allow the method
    int status = 200;
    if (client.location && client.location->redirectCode != 0)
        status = client.location->redirectCode;
    else if (client.location && !allowsMethod(*client.location, client.request.method))
        status = 405;
    else if (client.request.method == "POST" && !isCgi(client.location, client.request.gpath))
        status = checkPost(client.request, client.location);   // post_checks.cpp; CGI scripts take POST without upload_store

    if (status != 200)
    {
        client.request.code = status;
        client.parser.stage = ParseStage::failed;
        return ParseStage::failed;
    }
    startBody(client.request, client.parser);
    // body bytes may already be in the buffer
    return parseRequest(client.requestBuffer, client.request, client.parser);
}

// The response for a request answered before its body was read (stage failed).
static std::string buildEarlyResponse(const Client &client)
{
    int code = client.request.code;

    if (client.location && code == client.location->redirectCode)
        return buildRedirectResponse(code, client.location->redirectTarget);
    if (code == 405 && client.location)
        return buildMethodNotAllowedResponse(*client.location);
    return buildErrorResponse(code, errorPagesFor(client));
}

int client_ (uint32_t flags, int fd, int poll_fd, std::unordered_map<int, Client> &clients)
{
    auto found = clients.find(fd);
    if (found == clients.end())
        return 1;
    Client &client = found->second;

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
            stage = handleHeaders(client);
        discardParsed(client.requestBuffer, client.parser);

        if (stage == ParseStage::failed)
        {
            // answered before the whole request was read (error or redirect); the client
            // may still be sending, so drain after the response
            client.responseBuffer = buildEarlyResponse(client);
            client.drainAfterSend = true;
        }
        else if (stage == ParseStage::done)
        {
            // TODO response builder: Request + client.server/location in, response string out
            // (replaces the hardcoded path).
            // ---- CGI (added) ----
            if (cgiRequest(client, fd, poll_fd, clients))   // CGI: script started (or error queued)
                return 1;
            // ---- end CGI ----
            if (client.request.method == "POST")
                client.responseBuffer = handleUpload(*client.location, client.request, errorPagesFor(client));
            else if (client.request.method == "GET")
                client.responseBuffer = handleGet(client.location, client.request, errorPagesFor(client));
            else
                client.responseBuffer = handleDelete(client.location, client.request, errorPagesFor(client));

            // the request is handled: give its memory back now (an upload can be megabytes)
            // instead of when the client is dropped. clear() would keep the memory reserved.
            std::string().swap(client.requestBuffer);
            std::string().swap(client.request.body);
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
