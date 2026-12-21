*This project has been created as part of the 42 curriculum by hkonstan, fdreijer and lpieck.*

# webserv

## Description

webserv is a small HTTP/1.1 server written in C++17. It reads an nginx-style
configuration file and serves a static website, accepts file uploads, deletes
files and runs CGI scripts.

What it does:

- GET, POST and DELETE (other methods get a 501, wrong ones for a route get a 405)
- one `epoll` loop for everything: listening sockets, client sockets and CGI pipes,
  all non-blocking, watched for reading and writing
- several servers on different ports/interfaces, plus virtual hosts picked by
  the `Host` header when they share a port
- per-route settings: root, allowed methods, index file, autoindex,
  redirects, upload folder, body size limit, CGI interpreters
- custom error pages, and built-in ones when none is configured
- chunked request bodies (un-chunked before they reach the CGI)
- CGI for `.py`, `.pl`, `.sh` (any extension you map to an interpreter), with
  a timeout that kills scripts that run too long
- idle connection timeout, so no request hangs forever

The server only uses `fork` for CGI, and never looks at `errno` after a
read or write.

## Instructions

Build:

```
make          # builds ./webserv
make re       # full rebuild
make clean    # remove objects
make fclean   # remove objects and the binary
```

Run:

```
./webserv                    # uses config/default.conf
./webserv config/cgi.conf    # or give your own config file
```

Then open http://127.0.0.1:8080 in a browser (default config).

Some quick tests:

```
curl -i http://127.0.0.1:8080/
curl -i -X POST -F "file=@some.txt" http://127.0.0.1:8080/uploads
curl -i -X DELETE http://127.0.0.1:8080/uploads/some.txt
curl -i http://127.0.0.1:8080/cgi-bin/hello.py
```

Config example:

```
server {
    listen 127.0.0.1:8080;
    server_name localhost;
    error_page 404 errors/404.html;
    client_max_body_size 1M;

    location / {
        root www;
        methods GET;
        index index.html;
    }
    location /uploads {
        root www/uploads;
        methods GET POST DELETE;
        autoindex on;
        upload_store www/uploads;
        client_max_body_size 10M;
    }
    location /cgi-bin {
        root cgi-bin;
        methods GET POST;
        cgi .py /usr/bin/python3;
    }
}
```

Layout:

```
src/        source files
include/    headers
config/     example configuration files
www/        the demo website
cgi-bin/    test CGI scripts (including ones that loop or crash on purpose)
errors/     custom error pages
tests/      unit tests (make test)
```

Stop the server with Ctrl+C; it closes its sockets and kills running CGI scripts.

## Resources

- RFC 9110 and RFC 9112 (HTTP semantics and HTTP/1.1)
- RFC 3875 (CGI)
- `man epoll`, `man 2 socket`, `man 2 fork`, `man 2 execve`
- Beej's Guide to Network Programming
- the nginx documentation, to compare headers and status codes with a real server
- doctest, for the unit tests

Use of AI: an AI assistant (Claude) was used to review the code and to try to
break the server, for example with malformed requests, CGI scripts that hang
or flood output, and load tests. We looked at what it found and decided
ourselves what to change. It did not replace understanding the code, and
everything in the project can be explained by us.
