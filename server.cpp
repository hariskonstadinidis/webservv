/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   server.cpp                                         :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: hkonstan <hkonstan@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/11/21 15:15:07 by hariskon          #+#    #+#             */
/*   Updated: 2026/12/04 13:08:32 by hkonstan         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "main.hpp"

int server(uint32_t flags, int fd, int poll_fd, std::unordered_map<int, Client> &clients)
{
    
    // if (flags & (EPOLLERR | EPOLLHUP))
    // {
    //     handle error
    //     return 0; 
    // }
    
    if (flags & EPOLLIN)
    {
        int client_fd = accept(fd, nullptr, nullptr);
        if (client_fd == -1)
        {
            std::cerr << "accept failed: " << strerror(errno) << "\n";
            return 0;
        }
        if (!setupFd(client_fd))
        {
            std::cerr << "fcntl failed: " << strerror(errno) << "\n";
            close(client_fd);
            return 0;
        }
        std::cout << "client connected\n";
        
        epoll_event client_event{};
        client_event.events = EPOLLIN;
        client_event.data.fd = client_fd;
        
        if (epoll_ctl(poll_fd, EPOLL_CTL_ADD, client_fd, &client_event))
        {
            std::cerr << "epoll_ctl failed: " << strerror(errno) << "\n";
            close(client_fd);   // otherwise this fd leaks
            return 0;
        }

        Client new_client;
        new_client.listenFd = fd;
        clients.emplace(client_fd, new_client);
    }
    return 1;
}