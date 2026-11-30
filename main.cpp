/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   main.cpp                                           :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lpieck <lpieck@student.codam.nl>           +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/11/12 18:40:59 by hkonstan          #+#    #+#             */
/*   Updated: 2026/11/27 14:28:52 by lpieck           ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "main.hpp"

static volatile sig_atomic_t g_stop = 0;

static void handle_sigint(int)
{
    g_stop = 1;
}

int create_server()
{
    //CREATES SOCKET
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == -1)
    {
        std::cerr << "server socket creation failed: " << strerror(errno) << "\n";
        return 0;
    }
    //CREATES ADDRESS
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(8080);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    //BIND ADRESS TO THAT SOCKET
    if (bind(server_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == -1)
    {
        std::cerr << "bind: " << strerror(errno) << "\n";
        close(server_fd);
        return 0;
    }

    //PREPARE THE SOCKET TO RECEIVE REQUESTS
    if (listen(server_fd, 10) == -1)
    {
        std::cerr << "listen: " << strerror(errno) << "\n";
        close(server_fd);
        return 0;
    }
    return server_fd;
}

int main()
{
    //CREATES SOCKET
	int server_fd = create_server();
	if (server_fd == 0)
	{
		return 1;
	}

    //SIGINT SETS A FLAG; epoll_wait IS NEVER RESTARTED AFTER A SIGNAL, SO IT RETURNS EINTR
    signal(SIGINT, handle_sigint);

    //CREATE AN EVENT FOR THE SERVER
    epoll_event event{};
    event.events = EPOLLIN;
    event.data.fd = server_fd;
    
    //CREATE A POLL INSTANCE TO MONITOR THE REQUESTS
    int poll_fd = epoll_create(1);
    if (poll_fd == -1)
    {
        std::cerr << "epoll instance failed: " << strerror(errno) << "\n";
        close(server_fd);
        return 1;
    }
	
    //ADD SERVER SOCKET TO THE MONITORING INSTANCE
    if (epoll_ctl(poll_fd, EPOLL_CTL_ADD, server_fd, &event) == -1)
    {
        std::cerr << "epoll_ctl failed: " << strerror(errno) << "\n";
        close(poll_fd);
        close(server_fd);
        return 1;
    }

    //CREATE THE EVENT ARRAY TO STORE THE EVENTS EPOLL RETURNS
    epoll_event events[10]{};
    std::unordered_map<int, Client> clients;
    int exit_code = 0;

    while (!g_stop)
    {
        // 1s timeout: only a wake-up to re-check g_stop (a signal also interrupts it with EINTR)
        int ready = epoll_wait(poll_fd, events, 10, 1000);
        if (ready == -1)
        {
            if (errno == EINTR)
                continue;   // interrupted by a signal, loop condition checks g_stop
            std::cerr << "epoll_wait failed: " << strerror(errno) << "\n";
            exit_code = 1;  // epoll instance is unusable, shut down cleanly
            break;
        }

        for (int i = 0; i < ready; i++)
        {
            int fd = events[i].data.fd;
            uint32_t flags = events[i].events;

            // a failure only affects that one fd/client; the handlers log and clean up themselves
            if (fd == server_fd)
                server(flags, fd, poll_fd, clients);
            else
                client_(flags, fd, poll_fd, clients);
        }

        dropTimedOutClients(poll_fd, clients);
    }

    std::cout << "shutting down\n";
    for (auto &entry : clients)
        close(entry.first);
    clients.clear();
    close(server_fd);
    close(poll_fd);
    return exit_code;
}