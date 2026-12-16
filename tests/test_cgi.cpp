// Tests for the CGI module (cgi.cpp), through its public interface only:
// tryCgi(), cgiOwner(), cgiEvent() and checkCgiTimeouts(), the same calls the server makes.
// The scripts are the real ones in ../cgi-bin.
//
// Build and run from the project root:   make -C tests

#include "doctest.h"
#include "main.hpp"

#include <string>

// ---------------------------------------------------------------------------
// helpers
// ---------------------------------------------------------------------------

// Shows a response in a failure message with \r and \n visible.
static std::string show(const std::string &text)
{
    std::string out;                                                    // the readable copy
    for (char c : text)                                                 // every character of the response
    {
        if (c == '\r')
            out += "\\r";                                               // make \r visible
        else if (c == '\n')
            out += "\\n";                                               // make \n visible
        else
            out += c;                                                   // anything else as is
    }
    return out;
}

// True when `text` contains `part`.
static bool has(const std::string &text, const std::string &part)
{
    return text.find(part) != std::string::npos;
}

// Does what the server does for one CGI request: tryCgi() starts the script, then an epoll loop hands
// every pipe event to cgiEvent() and checks the timeout, until the client has a response (max 20s).
// A socketpair stands in for the client's socket. Returns the response, or "" when there is none.
static std::string runCgi(const std::string &script, const std::string &method,
                          const std::string &query, const std::string &body)
{
    signal(SIGPIPE, SIG_IGN);                                           // like main(): a closed pipe must not kill us
    Location loc;                                                       // the cgi part of a location block
    loc.cgi = { { ".py", "/usr/bin/python3" }, { ".pl", "/usr/bin/perl" }, { ".sh", "/bin/sh" },
                { ".php", "/usr/bin/php-cgi" } };                       // php fails (502) where php-cgi is not installed
    int poll_fd = epoll_create(1);                                      // the event loop's epoll instance
    int pair[2];                                                        // pair[0] = "client socket", pair[1] = other side
    REQUIRE(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    epoll_event ev{};
    ev.events = EPOLLIN;                                                // registered like server() does for a new client
    ev.data.fd = pair[0];
    epoll_ctl(poll_fd, EPOLL_CTL_ADD, pair[0], &ev);
    std::unordered_map<int, Client> clients;                            // the server's client table
    Client &client = clients[pair[0]];                                  // one client with a parsed request
    client.request.method = method;
    client.request.gpath = "/cgi-bin/" + script;
    client.request.query = query;
    client.request.body = body;
    client.request.headers["host"] = "localhost";
    std::string response;
    if (tryCgi(client, pair[0], poll_fd, clients, loc, "../cgi-bin/" + script, "127.0.0.1", 8080))
    {
        epoll_event events[10];
        for (int round = 0; round < 200 && clients.count(pair[0]) && clients[pair[0]].responseBuffer.empty(); round++)
        {
            int ready = epoll_wait(poll_fd, events, 10, 100);           // wait at most 100ms per round
            for (int i = 0; i < ready; i++)
                if (cgiOwner(events[i].data.fd) != -1)                  // only pipe events, like main()'s dispatch
                    cgiEvent(events[i].data.fd, poll_fd, clients);
            checkCgiTimeouts(poll_fd, clients);                         // like main(), every round
        }
        if (clients.count(pair[0]))
            response = clients[pair[0]].responseBuffer;                 // what would be sent to the client
    }
    if (clients.count(pair[0]))
        drop_client(poll_fd, pair[0], clients);                         // stops the CGI and closes pair[0]
    close(pair[1]);
    close(poll_fd);
    return response;
}

// POSTs a body with a query string to an info script; its output must show both, plus the method.
#define CHECK_INFO(script, language)                                    \
    do {                                                                \
        std::string r_ = runCgi(script, "POST", "a=1&b=2", "hello body"); \
        INFO("response: ", show(r_));                                   \
        CHECK(r_.rfind("HTTP/1.1 200 OK\r\n", 0) == 0);                 \
        CHECK(has(r_, "text/plain"));   /* php-cgi writes "Content-type: text/plain;charset=UTF-8" */ \
        CHECK(has(r_, "language: " language "\n"));                     \
        CHECK(has(r_, "method: POST\n"));                               \
        CHECK(has(r_, "query: a=1&b=2\n"));                             \
        CHECK(has(r_, "body: hello body\n"));                           \
    } while (0)

// ---------------------------------------------------------------------------
// info scripts: environment variables + body
// ---------------------------------------------------------------------------

TEST_CASE("cgi: python gets the method, the query and the body")
{
    CHECK_INFO("info.py", "python");
}

TEST_CASE("cgi: perl gets the method, the query and the body")
{
    CHECK_INFO("info.pl", "perl");
}

TEST_CASE("cgi: shell gets the method, the query and the body")
{
    CHECK_INFO("info.sh", "shell");
}

TEST_CASE("cgi: php gets the method, the query and the body (fails where php-cgi is not installed)")
{
    CHECK_INFO("info.php", "php");
}

TEST_CASE("cgi: a GET without a body reaches the script with an empty body")
{
    std::string r = runCgi("info.py", "GET", "x=1", "");

    INFO("response: ", show(r));
    CHECK(r.rfind("HTTP/1.1 200 OK\r\n", 0) == 0);
    CHECK(has(r, "method: GET\n"));
    CHECK(has(r, "query: x=1\n"));
    CHECK(has(r, "body: \n"));
}

// ---------------------------------------------------------------------------
// timeout
// ---------------------------------------------------------------------------

TEST_CASE("cgi: a script that never finishes is killed and answered with 504 (takes 5s)")
{
    std::string r = runCgi("loop.py", "GET", "", "");

    INFO("response: ", show(r));
    CHECK(r.rfind("HTTP/1.1 504 Gateway Timeout\r\n", 0) == 0);
}
