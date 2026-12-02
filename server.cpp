/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   server.cpp                                         :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lpieck <lpieck@student.codam.nl>           +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/11/21 15:15:07 by hariskon          #+#    #+#             */
/*   Updated: 2026/11/27 18:53:29 by lpieck           ###   ########.fr       */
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