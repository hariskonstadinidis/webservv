/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   main.cpp                                           :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: hkonstan <hkonstan@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/11/12 18:40:59 by hkonstan          #+#    #+#             */
/*   Updated: 2026/12/04 14:19:57 by hkonstan         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "main.hpp"

static volatile sig_atomic_t g_stop = 0;

static void handle_sigint(int)
{
    g_stop = 1;
}

int main(int argc, char **argv)
{
    if (argc > 2)
    {
        std::cerr << "usage: " << argv[0] << " [config file]\n";
        return 1;
    }

    //PARSE THE CONFIG AND OPEN ONE LISTENING SOCKET PER host:port
    std::vector<ServerConfig> servers;
    std::vector<Listener> listeners;
    if (!parseConfig(argc == 2 ? argv[1] : "config/default.conf", servers)
        || !openListeners(servers, listeners))
        return 1;

    //SIGINT SETS A FLAG; epoll_wait IS NEVER RESTARTED AFTER A SIGNAL, SO IT RETURNS EINTR
    signal(SIGINT, handle_sigint);

    //A send() to a client that already hung up raises SIGPIPE, which would kill the server;
    //ignoring it makes send() fail instead, and sendResponse() drops just that client
    signal(SIGPIPE, SIG_IGN);

    //CREATE A POLL INSTANCE TO MONITOR THE REQUESTS
    int poll_fd = epoll_create(1);
    if (poll_fd == -1)
    {
        std::cerr << "epoll instance failed: " << strerror(errno) << "\n";
        closeListeners(listeners);
        return 1;
    }

    // the epoll fd is never read/written directly, so only close-on-exec applies
    if (fcntl(poll_fd, F_SETFD, FD_CLOEXEC) == -1)
    {
        std::cerr << "fcntl failed: " << strerror(errno) << "\n";
        close(poll_fd);
        closeListeners(listeners);
        return 1;
    }

    //ADD EVERY LISTENING SOCKET TO THE MONITORING INSTANCE
    for (const Listener &listener : listeners)
    {
        epoll_event event{};
        event.events = EPOLLIN;
        event.data.fd = listener.fd;
        if (epoll_ctl(poll_fd, EPOLL_CTL_ADD, listener.fd, &event) == -1)
        {
            std::cerr << "epoll_ctl failed: " << strerror(errno) << "\n";
            close(poll_fd);
            closeListeners(listeners);
            return 1;
        }
    }

    //CREATE THE EVENT ARRAY TO STORE THE EVENTS EPOLL RETURNS
    const int MAX_EVENTS = 1024;
    static epoll_event events[MAX_EVENTS];
    std::unordered_map<int, Client> clients;
    int exit_code = 0;
    std::chrono::steady_clock::time_point lastScan = std::chrono::steady_clock::now();

    while (!g_stop)
    {
        // 1s timeout: only a wake-up to re-check g_stop (a signal also interrupts it with EINTR)
        int ready = epoll_wait(poll_fd, events, MAX_EVENTS, 1000);
        if (ready == -1)
        {
            if (errno == EINTR)
                continue;   // interrupted by a signal, loop condition checks g_stop
            std::cerr << "epoll_wait failed: " << strerror(errno) << "\n";
            exit_code = 1;  // epoll instance is unusable, shut down cleanly
            break;
        }

        g_closedThisRound.clear();
        for (int i = 0; i < ready; i++)
        {
            int fd = events[i].data.fd;
            uint32_t flags = events[i].events;
            if (g_closedThisRound.count(fd))
                continue;

            // a failure only affects that one fd/client; the handlers log and clean up themselves
            try
            {
                if (const Listener *listener = findListener(listeners, fd))
                    server(flags, listener, poll_fd, clients);
                // ---- CGI (added) ----
                else if (cgiOwner(fd) != -1)            // CGI: event on a script's pipe
                    cgiEvent(fd, poll_fd, clients);
                // ---- end CGI ----
                else
                    client_(flags, fd, poll_fd, clients);
            }
            catch (const std::exception &error)
            {
                std::cerr << "dropping client after error: " << error.what() << "\n";
                int victim = cgiOwner(fd) != -1 ? cgiOwner(fd) : fd;
                if (clients.count(victim))
                    drop_client(poll_fd, victim, clients);
            }
        }

        if (std::chrono::steady_clock::now() - lastScan < std::chrono::seconds(1))
            continue;
        lastScan = std::chrono::steady_clock::now();
        for (const Listener &listener : listeners)
        {
            epoll_event resumed{};
            resumed.events = EPOLLIN;
            resumed.data.fd = listener.fd;
            epoll_ctl(poll_fd, EPOLL_CTL_MOD, listener.fd, &resumed);
        }
        // ---- CGI (added) ----
        checkCgiTimeouts(poll_fd, clients);         // CGI: 504 for scripts that run too long
        // ---- end CGI ----
        dropTimedOutClients(poll_fd, clients);
    }

    std::cout << "shutting down\n";
    for (auto &entry : clients)
    {                                           // CGI (added): braces, the loop now has two lines
        // ---- CGI (added) ----
        stopCgi(entry.second.cgi, poll_fd);     // CGI: kill + reap running scripts
        // ---- end CGI ----
        close(entry.first);
    }                                           // CGI (added): closing brace
    clients.clear();
    closeListeners(listeners);
    close(poll_fd);
    return exit_code;
}