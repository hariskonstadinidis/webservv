# File uploads in webserv

## Context
Right now `readRequest()` (request.cpp) stops as soon as it sees `\r\n\r\n`. Any body bytes that came in with the same `recv` stay unread at the end of `requestBuffer`. Nothing reads the rest of the body, and the server answers with the hardcoded page and closes the socket. Closing with unread data can send an RST. The config side already exists: `Location::uploadStore` (empty means uploads are off), `Location::maxBodySize` (inherited from the server) and `Location::methods`. config/default.conf already has `location /uploads { upload_store uploads; client_max_body_size 10M; }`. So an upload needs four things: parse the headers, route the request, read the body as its own stage, and write the file.

## Design

### 1. Split reading into two phases (main.hpp, request.cpp)
- Add to `Client`: `enum class Phase { headers, body } phase`, an `HttpRequest request` (method, target/path, version, header map with lowercased keys, body), `size_t contentLength`, `bool chunked`, and a pointer to the matched `const Location *`.
- `readRequest()` keeps doing one `recv` per event. In `headers` phase, once `\r\n\r\n` is found:
  - parse the request line and headers (a new `parseHeaders()`; malformed input gives 400);
  - move the bytes after `\r\n\r\n` into `request.body`; they are the start of the body;
  - switch to `body` phase if there is `Content-Length > 0` or `Transfer-Encoding: chunked`.
- Add `ReadResult` values: `body_too_large` (413), `bad_request` (400), `length_required` (411: POST with neither header).
- In `body` phase, append to `request.body` until its size equals `contentLength`. For chunked bodies, decode incrementally (hex size line, data, CRLF, end at `0\r\n\r\n`) and keep the undecoded rest in `requestBuffer`.

### 2. Route before reading the body (new routing.cpp)
- `findServer(listenFd, Host)` picks from that listener's `servers`, with the first one as default (listeners.cpp).
- `findLocation(server, path)` takes the first location whose `path` is a prefix. Locations are already sorted longest first by `finishServer`.
- Check these right after the headers, before reading any body:
  - method not in `location.methods` → 405 + `Allow` header;
  - `Content-Length > location.maxBodySize` → 413;
  - POST with empty `uploadStore` → 403.
  
  Each of these sets `drainAfterSend = true`, which reuses the existing drain path in client.cpp, the same way 431 does today. This rejects a 1 GB upload without reading it. For chunked bodies, check the limit against the decoded size as the body arrives.

### 3. Store the upload (new upload.cpp)
- `handleUpload(const Location &, HttpRequest &)` returns the response string.
- `Content-Type: multipart/form-data; boundary=X` (browser forms, `curl -F`): split on `--X`; for each part, read `Content-Disposition: ... filename="..."`; the file data is the part body without its trailing `\r\n`. Buffer the whole body first. It is capped by `client_max_body_size` (10M here), and a streaming multipart parser is a lot more code for no real gain in this project.
- Any other content type (`curl --data-binary`): store the raw body. Use the last path segment as the name, or a generated one (`upload_<n>`).
- Filename safety: keep only the basename and reject names that are empty, `.`/`..`, or contain `/`. Otherwise `../../etc/x` escapes the upload directory.
- Write with `open(dir + "/" + name, O_WRONLY|O_CREAT|O_EXCL, 0644)` and loop `write` until everything is written. If the file already exists, retry with a numeric suffix. Regular files don't have to go through epoll.
- Responses:
  - success: `201 Created` with a `Location:` header pointing at the file and a small HTML body;
  - upload dir missing or `open` fails: `500`;
  - multipart without a boundary: `400`.
- response.cpp: generalise `buildHtmlResponse` into `buildResponse(code, reason, extraHeaders, body)` so 201/405 can carry their headers. `buildErrorResponse` stays as it is.

### 4. Wire it up (client.cpp)
- `incomplete` now covers "headers not done" and "body not done". On `complete`: POST with an upload location → `handleUpload`; otherwise the current page.
- Timeouts need no change. `touch()` runs on every read, so a slow but steady upload stays alive, and a stalled one is dropped after 10s.
- Add `routing.cpp` and `upload.cpp` to the Makefile.

All of this uses only allowed functions (`recv`, `open`, `write`, `close`, `stat`/`access` to check the store directory). The body reader is a separate stage, so CGI can reuse it later.

## Files
main.hpp, request.cpp, client.cpp, response.cpp, Makefile; new routing.cpp, upload.cpp. Reuse listeners.cpp `Listener::servers` and the sorted `ServerConfig::locations`.

## Verification
`make re && ./webserv`, then:
- `curl -i -F "file=@some.png" http://127.0.0.1:8080/uploads/` → 201, and `cmp` the file in `uploads/` against the original
- `curl -i --data-binary @some.png http://127.0.0.1:8080/uploads/raw.png` → 201
- `curl -i -H "Transfer-Encoding: chunked" --data-binary @some.png http://127.0.0.1:8080/uploads/c.png` → 201
- 11 MB file → 413, and curl gets the response (no "connection reset")
- POST to `/` → 405 with `Allow`; POST without length via `nc` → 411
- `-F "file=@x;filename=../../evil"` → stored as `evil` inside `uploads/`, or rejected
- send headers, then the body slowly in pieces with `nc`, to exercise the partial body reads
