/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   client.cpp                                         :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lpieck <lpieck@student.codam.nl>           +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/11/21 15:15:10 by hariskon          #+#    #+#             */
/*   Updated: 2026/11/27 14:38:17 by lpieck           ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "main.hpp"


// Appends the received bytes to the client's request buffer.
// Returns true once the full request headers have arrived.
static bool append_bytes(std::unordered_map<int, Client> &clients, int fd,
                         const char *data, size_t len)
{
    auto it = clients.find(fd);
    if (it == clients.end())
        return false;

    Client &c = it->second;
    c.requestBuffer.append(data, len);
    return c.requestBuffer.find("\r\n\r\n") != std::string::npos;
}


static void drop_client(int poll_fd, int fd, std::unordered_map<int, Client> &clients)
{
    epoll_ctl(poll_fd, EPOLL_CTL_DEL, fd, nullptr);
    close(fd);
    clients.erase(fd);
}

int client_ (uint32_t flags, int fd, int poll_fd, std::unordered_map<int, Client> &clients)
{
    if (flags & EPOLLIN)
    {
        char buffer[4096];

        ssize_t n = recv(fd, buffer, sizeof(buffer), 0);
        if (n > 0)
        {
            std::cout << "request received\n";
            if (append_bytes(clients, fd, buffer, n)) // /r/n/r/n is found
            {
                // request complete: now we want to write the response
                epoll_event event{};
                event.events = EPOLLOUT;
                event.data.fd = fd;
                if (epoll_ctl(poll_fd, EPOLL_CTL_MOD, fd, &event) == -1)
                {
                    std::perror("epoll mod failed");
                    drop_client(poll_fd, fd, clients);
                    return (1);
                }
            }
            // else: incomplete request, stay on EPOLLIN
        } else if (n == 0) {
            drop_client(poll_fd, fd, clients);
            return (1);
        } else if (n < 0) {
            std::cerr << "recv failed on fd " << fd << "\n";
            drop_client(poll_fd, fd, clients);
            return (1);
        }
    }
    if (flags & EPOLLOUT)
    {
        std::ifstream file("index.html");
        std::stringstream ss;
        ss << file.rdbuf();

        std::string html = ss.str();

        std::string response =
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/html\r\n"
        "Content-Length: " + std::to_string(html.size()) + "\r\n"
        "Connection: close\r\n"
        "\r\n"
        + html;
        send(fd, response.data(), response.size(), 0);
        epoll_ctl(poll_fd, EPOLL_CTL_DEL, fd, nullptr);
        close(fd);
        clients.erase(fd);
    }
    return 1;
}