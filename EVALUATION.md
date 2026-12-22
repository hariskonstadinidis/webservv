# webserv: mock evaluation

Evaluated on 2026-12-22, commit `7a1acf4`, against the evaluation sheet. **No code was changed.**
Tests ran on a clean export of `HEAD`, on Linux (WSL2). Items marked *(code reading)* were not reproduced.

## Verdict

**Likely pass.** I found no crash, memory leak or fd leak, and none of the sheet's "grade is 0" conditions
under a normal reading. Fix or check these before the defence:

| # | Issue | Why it matters |
|---|---|---|
| A1 | `make` fails in your current checkout | Looks like "Invalid compilation" if you defend from this folder |
| A2 | The project is C++17; confirm that your subject allows it | Public copies of the subject require C++98 |
| A3 | Regular files are read and written outside `epoll` | The sheet says "ANY file descriptor" goes through it |
| B1 | A flooding CGI script makes the server use GBs of memory | Evaluators are invited to try bad scripts |
| B2 | A CGI that crashes after printing something returns 200 | "An error should be visible in case of a problem" |
| B3 | Processes started by a CGI survive its timeout | Leftover processes after a 504 |
| B4 | A few status codes are wrong | "If any status code is wrong, don't give any related points" |

---

## Findings

### A. Could affect the whole grade

**A1. `make` fails in the existing checkout.**
`make: *** No rule to make target 'main.cpp', needed by 'build/main.o'.  Stop.`
The ignored `build/` folder still has `.d` files from before the move to `src/` and `include/`.
A fresh clone builds fine. Teammates with an old `build/` will hit this too.
*Fix:* `make fclean && make`, or defend from a fresh clone.

**A2. C++ standard** (`Makefile:2`, `-std=c++17`).
The public copies of the subject I found require C++98; I could not get the official Codam PDF.
The code cannot compile as C++98 (`auto`, `chrono`, `unordered_map`, `enum class`).
*Action:* check your own subject PDF and have the relevant line ready.

**A3. Disk files bypass `epoll`.**
- `src/file_utils.cpp:48`: `read()` loop for served files
- `src/upload_storage.cpp:54`: `write()` loop for uploads
- `src/response.cpp:4`: `ifstream` for error pages

Sockets and CGI pipes all go through `epoll`. Linux `epoll` refuses regular files (`epoll_ctl` gives `EPERM`),
so this is the normal design. Some versions of the subject reportedly exempt regular disk files; I could not verify yours.
*Action:* check the wording and rehearse the answer.

**A4. "Read and write AT THE SAME TIME": expect the question.**
One `epoll_wait` (`src/main.cpp:87`) watches reads and writes together, but each client is registered for
`EPOLLIN` *or* `EPOLLOUT`, never both. That fits the request-then-response flow. A strict evaluator may ask about it.

### B. Real bugs an evaluator could find

**B1. CGI output has no size limit** (`src/cgi.cpp:264`).
A script printing forever took the server from 4 MB to **1.9 GB in about 3 seconds**. Other requests slowed to
0.3-0.45 s. I had capped the server at 6 GB: it hit `bad_alloc`, survived, and dropped the client with **no HTTP response**.
Without a cap, the 5 s timeout is the only limit, so the kernel could kill the server on a small machine.
*Fix:* cap the output size and answer 502.

**B2. The CGI exit status is ignored** (`src/cgi.cpp:146`, `:268`).
A script that prints `Content-Type` and `half`, then raises an exception, gets `200 OK` with the partial body.
Scripts that crash before any output correctly get 502.
*Fix:* check the `waitpid` status. `stopCgi` currently sends `SIGKILL` before reaping, so it must first let the
script exit without blocking.

**B3. Only the direct CGI child is killed** (`src/cgi.cpp:153`).
After a 504 on a `.sh` script running `sleep 60`, the `sleep` was still running. All three `sleep` processes
from my two test scripts survived.
*Fix:* a process group would do it, but `setpgid` is probably not on the allowed function list. At least know the limitation.

**B4. Wrong or inconsistent status codes.**

| Case | Now | Expected | Where |
|---|---|---|---|
| POST to a path no location matches | 403 | 404 (GET and DELETE give 404) | `src/post_checks.cpp:20` |
| Upload with a 300-character file name | 500 | 400 (client error) | `src/upload_storage.cpp:79` |
| GET of a readable file while the server is out of fds | 403 | 500 or 503 | `src/get_handler.cpp:37` |
| CGI prints `Location:` without `Status:` | 200 | 302 (RFC 3875), so the browser does not redirect | `src/cgi.cpp:182` |
| `Transfer-Encoding: gzip` then a second one, `chunked` | 201 | 400 or 501 | `src/request_parser.cpp:348` |

**B5. CGI source code is served as a download.**
With the default config, `GET /cgi-bin/info.php` returns 200 and the PHP source, because `.php` is not mapped.
*Fix:* remove `info.php`, or refuse unmapped files in CGI locations.

**B6. A slow client can hold a connection almost forever** (`src/client.cpp:109`).
Every received byte resets the 10 s idle timer. A client sending 1 byte every 4 s was still connected after 32 s.
Relevant to "check if there is no hanging connection".
*Fix:* add a total deadline for receiving the headers.

**B7. `make test` fails without `php-cgi`.**
The PHP case fails and `make test` exits with an error. The other 5 CGI cases and all 134 parser cases pass.
*Fix:* skip the PHP case when the interpreter is missing.

### C. Minor

1. **CGI keeps running after the client leaves.** The comment at `src/cgi.cpp:133` says a disconnect is noticed, but a
   normal close is not (that needs `EPOLLRDHUP`). `loop.py` kept running until its timeout.
2. **Large files block everyone.** Files are loaded whole into memory. During a 1 GB download another client waited 1.8 s,
   and the server used over 1 GB.
3. **HEAD gives 501.** The subject only asks for GET, POST and DELETE, but evaluators often type `curl -I`.
4. **No `100 Continue`.** curl uploads over 1 MB take 1 s longer, because curl waits for it.
5. **Reset after an early error with a large body.** Above the 64 KB drain limit (`src/request.cpp:21`) the connection is
   reset. The 413 still arrived in every test: 40/40 raw-socket and 32/32 Chromium.
6. **No response on idle timeout.** The connection closes silently; 408 would be clearer.
7. **SIGTERM is not handled.** `kill <pid>` leaves a running CGI behind (seen with `loop.py`). Ctrl+C cleans up correctly.
8. **Config gaps.** Accepted silently:
   - a `root` that does not exist
   - a missing `;` after `server_name` (the next directive is swallowed as names)
   - server names differing only in case on one port
   - `upload_store ./cgi-bin`, which bypasses the check against uploading into a CGI folder
9. **Failed uploads can leave a partial file** if the disk fills up (`src/upload_storage.cpp:84`) *(code reading)*.
10. **HTTP details.** No `Date` header; `GET http://host/ HTTP/1.1` and a blank line before the request both give 400.
11. **MIME types.** Missing `webp`, `woff2`, `xml`, `webm`, `mp3`. They are sent as `application/octet-stream`.
12. **CGI environment.** `PATH` and `REMOTE_ADDR` are not set.
13. **`TODO.md` is out of date.** Several points (prefix matching, redirects, DELETE, error pages) are already done.
    It is untracked, so it is not submitted.

---

## Evaluation sheet, point by point

### Code

| Check | Result |
|---|---|
| I/O multiplexing | `epoll`, level-triggered |
| Only one, in the main loop | PASS: one `epoll_wait`, `src/main.cpp:87` |
| Reads and writes at the same time | PASS, see A4 |
| One read or write per client per loop | PASS for sockets: one `recv` or one `send` per event. A running CGI can have one `read` and one `write`, on two different pipes |
| Client removed on error | PASS for sockets. A CGI pipe read error gives 502; a write error closes that pipe |
| Both -1 and 0 checked | PASS: `src/request.cpp:8,32`, `src/response.cpp:100`, `src/cgi.cpp:167-169,262-268`, `src/file_utils.cpp:49-51`, `src/upload_storage.cpp:55` |
| No `errno` after read/recv/write/send | PASS: only used after `accept`, `open`, `epoll_*`, `fcntl` and socket setup |
| No I/O outside `epoll` | PASS for sockets and pipes; disk files, see A3 |
| Compiles, no relink | PASS on a clean copy; existing checkout, see A1 |

Path to show the evaluator: `main.cpp:87` -> `client_()` `client.cpp:94` -> `readRequest()` `request.cpp:3` ->
`parseRequest()` -> handler -> `set_events(EPOLLOUT)` `client.cpp:158` -> `sendResponse()` `response.cpp:94`.

### Configuration

| Check | Result |
|---|---|
| Several ports | PASS |
| Several hostnames (`curl --resolve`) | PASS; an unknown host gets the first server |
| Custom 404 page | PASS |
| Body limit | PASS: 1024 bytes gives 201, 1025 gives 413 on a 1K limit |
| Routes to different directories | PASS |
| Default file for a directory | PASS |
| Methods per route | PASS: 405 with an `Allow` header |

For the body limit demo use `/small-upload`. A POST to `/` gives 405, because that route only allows GET.

### Basic checks

| Check | Result |
|---|---|
| GET, POST, DELETE | PASS: 200, 201, 204; deleting again gives 404 |
| Unknown methods | PASS: 501, no crash |
| Upload and get back | PASS: 3 MB file identical, both multipart and chunked |
| Path traversal (`..`, `%2e%2e`) | PASS: 400 |
| 3000 randomly corrupted requests | PASS: server still answering |

### CGI

| Check | Result |
|---|---|
| GET and POST with Python, Perl, shell | PASS |
| Correct working directory | PASS: a script in a subfolder opened a relative file |
| Chunked and 15 MB bodies | PASS |
| Infinite loop | PASS: 504 after about 5 s, other clients served meanwhile |
| Syntax error, exception, no output, bad headers | PASS: 502 |
| 70 looping scripts at once | PASS: 64 get 504, 6 get 503 (the limit), no zombies |
| Crash after partial output / endless output | **FAIL**: B2, B1 |
| PHP | Not tested, `php-cgi` is not installed |

### Browser (headless Chromium)

| Check | Result |
|---|---|
| Static site with CSS, JS, SVG | PASS: all 200 with correct types |
| Wrong URL, directory listing, redirect | PASS: 404, listing, 302 |
| Uploads below and above the limit | PASS: 201 and 413 |

Repeat this once in your team's reference browser.

### Ports

| Check | Result |
|---|---|
| Different sites on different ports | PASS |
| Same port twice | PASS: refused with a clear message. Allowed only when the server names differ (virtual hosts) |
| Two processes sharing a port | PASS: the second exits with "Address already in use", the first keeps working |

### Siege and stress

| Run (`siege -b`) | Requests | Availability | Requests/s |
|---|---|---|---|
| empty page, 25 clients, 15 s | 237,743 | 100% | 15,085 |
| `/`, 25 clients, 10 s | 139,428 | 100% | 13,984 |
| empty page, 100 clients | 100,000 | 100% | 17,391 |
| empty page, 255 clients (two runs) | 204,000 | 100% | about 17,000 |
| `/files/` listing, 100 clients | 50,000 | 100% | 13,550 |
| Python CGI, 10 clients, 6 s | 2,542 | 100% | 451 |

- **Memory:** stayed at about 4 MB throughout. Valgrind: 0 bytes in use at exit, 0 errors, no open sockets or pipes.
- **Hanging connections:** none; back to 6 fds after every run.
- **Out of file descriptors** (limit 30): survived and recovered.

**Siege can hang during the demo.** Siege 4.0.7 with `-t` froze at 100 and at 255 clients. At 100, I checked: the server
had closed everything and still answered, while siege held 99 dead sockets with its threads stuck on a lock.
Use `-c25 -t15S`, or a fixed count such as `-c100 -r1000`.

---

## Questions to prepare

- How does `epoll` work, and how does it differ from `select()` and `poll()`?
- Why is `errno` not checked after `recv`/`send`? What happens on `EAGAIN`?
- Why don't disk files go through `epoll`? (A3)
- What stops a CGI script from blocking the server?
- Why does the whole server refuse to start when one port is taken? (`openListeners`, `src/listeners.cpp:103`)
- Why does every response send `Connection: close`?

## Suggested order

1. A1, A2 and A3: a clean build, and reading the subject.
2. B1, B2 and B4: the likeliest to cost points.
3. B5 and B7: quick clean-ups.
4. B3, B6 and section C, if there is time.
