# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

`webserv`: an HTTP server in C++ (42-school style project; file headers are 42 headers). Currently a single-threaded, non-blocking-style epoll server that reads an nginx-like config file, listens on every `listen` address in it, and answers every request with a hardcoded file (`sockets-and-epoll.html`). The config's per-location rules (methods, root, index, autoindex, redirect, upload, error pages, body size, CGI) are parsed and validated but not applied yet: request parsing and routing are still to do (see the comments in `client.cpp`). CGI will be added later; only the `cgi` directive exists so far.

## Allowed external functions (hard constraint)

Only these external functions may be used. Do not introduce calls outside this list:

`execve, pipe, strerror, gai_strerror, errno, dup, dup2, fork, socketpair, htons, htonl, ntohs, ntohl, select, poll, epoll (epoll_create, epoll_ctl, epoll_wait), kqueue (kqueue, kevent), socket, accept, listen, send, recv, chdir, bind, connect, getaddrinfo, freeaddrinfo, setsockopt, getsockname, getprotobyname, fcntl, close, read, write, waitpid, kill, signal, access, stat, open, opendir, readdir, closedir`

The code currently sticks to this list: SIGINT uses `signal` (not `sigaction`), the epoll instance uses `epoll_create` (not `epoll_create1`), and errors are reported with `strerror(errno)` (not `perror`). Keep it that way in new code.

## Build and run

```
make          # c++ -Wall -Wextra -Werror main.cpp server.cpp client.cpp request.cpp response.cpp timeout.cpp config_utils.cpp config_directives.cpp config_parser.cpp listeners.cpp -o webserv
make re       # clean + rebuild
make clean    # removes the binary
./webserv [config]   # default config/default.conf (127.0.0.1:8080 and :8081); Ctrl-C (SIGINT) shuts down cleanly
curl -i http://127.0.0.1:8080/
```

- No `-std` flag is set; the code relies on the compiler default (uses `enum class`, `nullptr`, `std::unordered_map`).
- The Makefile target has no source dependencies, so `make` does not rebuild after edits when `webserv` already exists; use `make re`.
- There is no test suite or linter. Verify by building and hitting the server with `curl`/`nc`; test config errors by feeding small broken config files (each must print `config:<line>: ...` and exit 1).
- `index.html` is currently unused; the served file is hardcoded in `client.cpp`.

## Architecture

Single epoll event loop in `main.cpp`; all state lives in `std::unordered_map<int, Client> clients` keyed by fd, passed by reference into the handlers.

- Config code is split over `config.hpp` and three `config_*.cpp` files; the sockets live separately in `listeners.hpp`/`listeners.cpp`. `config.hpp` holds the public types (`Location`, `ServerConfig`, `parseConfig`) and, in `namespace cfg`, the parser internals (`Token`, `UNLIMITED`, helper prototypes, the `Parser` class). `Listener::servers` points into the `ServerConfig` vector, which must outlive it.
  - `config_utils.cpp`: `tokenize()`, `fail()` (prints `config:<line>: <msg>`, no exceptions), value parsers (`parseNumber`, `parseSize`, `parseHost`, `parseListen`), argument checks (`once`, `argCount`, `parseBodySize[Once]`) and the `Parser` token cursor (`expect`, `readArgs`).
  - `config_directives.cpp`: one function per directive (`parseMethods`, `parseReturn`, `parseCgi`, ...) that validates its arguments and stores the result; `parseErrorPage` is shared by server and location.
  - `config_parser.cpp`: `Parser` (`parse`, `parseServer`, `parseLocation`, dispatch by directive name, inheritance/sorting in `finishServer`, `checkConflicts`) and `parseConfig()`. Locations come out sorted longest path first, already inheriting the server's `error_page`/`client_max_body_size`.
  - `listeners.hpp`/`listeners.cpp` (not config parsing): the `Listener` struct and `openListeners()` groups servers by unique host:port into `Listener`s (servers sharing a port share one socket, first one is the default) and creates each socket via `getaddrinfo` (`inet_pton`/`inet_addr` are not allowed) + `SO_REUSEADDR`; plus `findListener()`/`closeListeners()`.
- `main.cpp`: `main(argc, argv)` parses the config (`argv[1]` or `config/default.conf`), opens the listeners, registers them with epoll, installs the SIGINT handler via `signal` (it sets `g_stop`; `epoll_wait` is never restarted after a signal, so it returns `EINTR` and the loop re-checks `g_stop`; 1s timeout as a backstop), then dispatches each event: listener fd (`findListener`) → `server()`, any other fd → `client_()`. A handler failure never stops the loop; `EINTR` from `epoll_wait` is ignored and any other `epoll_wait` error exits after cleanup. On exit it closes all client and listener fds.
- `server.cpp` (`server()`): `accept`s a connection, registers it with `EPOLLIN`, inserts a `Client` with `listenFd` set (so routing can later pick the server by `Host` among that listener's servers).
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
