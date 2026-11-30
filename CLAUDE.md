# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

`webserv`: an HTTP server in C++ (42-school style project; file headers are 42 headers). Currently a single-threaded, non-blocking-style epoll server on `127.0.0.1:8080` that answers every request with a hardcoded file (`sockets-and-epoll.html`). Request parsing, routing, config files and error pages are not implemented yet (see the `TODO`/comments in `client.cpp`).

## Allowed external functions (hard constraint)

Only these external functions may be used. Do not introduce calls outside this list:

`execve, pipe, strerror, gai_strerror, errno, dup, dup2, fork, socketpair, htons, htonl, ntohs, ntohl, select, poll, epoll (epoll_create, epoll_ctl, epoll_wait), kqueue (kqueue, kevent), socket, accept, listen, send, recv, chdir, bind, connect, getaddrinfo, freeaddrinfo, setsockopt, getsockname, getprotobyname, fcntl, close, read, write, waitpid, kill, signal, access, stat, open, opendir, readdir, closedir`

The code currently sticks to this list: SIGINT uses `signal` (not `sigaction`), the epoll instance uses `epoll_create` (not `epoll_create1`), and errors are reported with `strerror(errno)` (not `perror`). Keep it that way in new code.

## Build and run

```
make          # c++ -Wall -Wextra -Werror main.cpp server.cpp client.cpp request.cpp response.cpp timeout.cpp -o webserv
make re       # clean + rebuild
make clean    # removes the binary
./webserv     # listens on 127.0.0.1:8080, Ctrl-C (SIGINT) shuts down cleanly
curl -i http://127.0.0.1:8080/
```

- No `-std` flag is set; the code relies on the compiler default (uses `enum class`, `nullptr`, `std::unordered_map`).
- The Makefile target has no source dependencies, so `make` does not rebuild after edits when `webserv` already exists; use `make re`.
- There is no test suite or linter. Verify by building and hitting the server with `curl`/`nc`.
- `index.html` is currently unused; the served file is hardcoded in `client.cpp`.

## Architecture

Single epoll event loop in `main.cpp`; all state lives in `std::unordered_map<int, Client> clients` keyed by fd, passed by reference into the handlers.

- `main.cpp`: creates/binds/listens the socket (port and loopback address hardcoded), registers it with epoll, installs the SIGINT handler via `signal` (it sets `g_stop`; `epoll_wait` is never restarted after a signal, so it returns `EINTR` and the loop re-checks `g_stop`; 1s timeout as a backstop), then dispatches each event: listening fd → `server()`, any other fd → `client_()`. A handler failure never stops the loop; `EINTR` from `epoll_wait` is ignored and any other `epoll_wait` error exits after cleanup. On exit it closes all client fds.
- `server.cpp` (`server()`): `accept`s a connection, registers it with `EPOLLIN`, inserts a `Client`.
- `client.cpp` (`client_()`): the per-connection state machine, driven by epoll flags:
  1. `EPOLLERR|EPOLLHUP` → drop client.
  2. `EPOLLIN` → `readRequest()` (appends to `Client::requestBuffer`); `incomplete` keeps waiting, anything other than `complete` drops the client, `complete` builds `responseBuffer` and switches the fd to `EPOLLOUT` via `epoll_ctl(MOD)`.
  3. `EPOLLOUT` → `sendResponse()` sends from `responseBuffer` at offset `bytesSent`; `failed` drops the client, and `finished` drops it too (always `Connection: close`, no keep-alive) unless `drainAfterSend` is set.
  4. Draining: an error response sent before the whole request was read (currently 431 from `too_large`) sets `drainAfterSend`. After sending, the client switches back to `EPOLLIN` with `draining = true`, and `drainInput()` discards input until the client closes, `recv` fails or 64 KB is drained. This avoids closing with unread data, which makes the kernel send an RST that can destroy the response (`shutdown` is not on the allowed list).
  `drop_client()` is the single cleanup path: `EPOLL_CTL_DEL`, `close`, erase from the map. Each event refreshes `Client::lastActivity` via `touch()`, except while draining.
- `timeout.cpp`: `dropTimedOutClients()` runs after every loop iteration (at least once a second) and drops clients idle longer than 10s, or draining longer than 2s since the drain started. Uses `std::chrono::steady_clock` (the allowed list has no time functions).
- `request.cpp`: `readRequest()` does one `recv` of up to 4096 bytes per readiness event, appends to the buffer, and reports via `ReadResult` whether `\r\n\r\n` has been seen (header cap `MAX_HEADER_SIZE` = 8192). Only headers are detected; no parsing and no body handling yet.
- `response.cpp`: `buildHtmlResponse(path)` reads a file and wraps it in a `200 OK` response; `buildErrorResponse(code)` serves `errors/<code>.html` or a generated fallback page; `sendResponse()` does one partial-send-aware `send` per `EPOLLOUT` event, reporting `SendResult`.
- `main.hpp`: shared header: `Client` struct, the `State`/`SendResult`/`ReadResult` enums, and all cross-file prototypes. Add new shared types and declarations here.

Handlers communicate outcomes through enums (`ReadResult`, `SendResult`) rather than exceptions; `client_()` interprets them and decides when to drop the connection.

## Docs

`sockets-and-epoll.html` is a visual explainer of sockets and epoll (it is also the page the server currently serves).
