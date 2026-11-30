#include "main.hpp"

// How long a client may go without any activity before it is dropped.
static const std::chrono::seconds IDLE_TIMEOUT(10);
// How long a draining client gets in total to close its side (not reset by activity).
static const std::chrono::seconds DRAIN_TIMEOUT(2);

// Marks the client as active right now.
void touch(Client &client)
{
    client.lastActivity = std::chrono::steady_clock::now();
}

static bool timedOut(const Client &client, std::chrono::steady_clock::time_point now)
{
    std::chrono::seconds limit = client.draining ? DRAIN_TIMEOUT : IDLE_TIMEOUT;
    return now - client.lastActivity > limit;
}

// Drops every client that has exceeded its timeout. Called once per loop iteration;
// epoll_wait's 1s timeout guarantees this runs at least once a second.
void dropTimedOutClients(int poll_fd, std::unordered_map<int, Client> &clients)
{
    std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    std::vector<int> expired;

    // collect first: dropping erases from the map, which would break the iteration
    for (auto &entry : clients)
    {
        if (timedOut(entry.second, now))
            expired.push_back(entry.first);
    }
    for (int fd : expired)
    {
        std::cout << "client " << fd << " timed out\n";
        drop_client(poll_fd, fd, clients);
    }
}
