# File uploads (POST) in webserv

Scope of this branch: make POST work properly, so files can be uploaded. Other routing work (404 for unmatched paths, 405 for GET/DELETE, redirects, location prefix matching) is Haris's and is tracked in `TODO.md`.

## Context
Haris's request parser is on `main` (merge `c56cd98`, see `request_parser.hpp`) and merged into `upload`:
- it parses the request line and headers into `Client::request`;
- it reads the body, both with `Content-Length` and chunked, into `request.body`;
- it stops at `ParseStage::headers_done`, so the body limit can be set before any body is read, and `startBody()` answers 413 when the `Content-Length` is too large;
- it rejects `..` segments in the path and answers bad requests with 400/501/505, then drains.

His routing (`df82a5f`, merged as `b256660`) runs at `headers_done` in `client.cpp`: it sets `client.server` and `client.location` (null if no location matches), sets `client.parser.maxBodySize` from the location, and calls `startBody()`.

The config side exists too: `Location::uploadStore` (empty means uploads are off), `Location::maxBodySize`, `Location::methods`. `config/default.conf` has `location /uploads { methods GET POST DELETE; upload_store uploads; client_max_body_size 10M; }`.

So what is left for POST is: refuse POSTs that can't be uploads before reading the body, store the file, and a few body-related fixes.

## Design

### 1. Check a POST before reading its body (upload.cpp, client.cpp)
- Add `int checkPost(const Request &, const Location *)` that returns 200 or an error status. Call it in `client.cpp` at `headers_done`, after `findLocation()` and before `startBody()`, **only when the method is POST**. Other methods go on as they do now.
  - no matching location (`location` is null) → 403 (nowhere to store it; don't dereference the null pointer);
  - POST not in `location->methods` → 405, with an `Allow` header listing `location->methods`;
  - `location->uploadStore` is empty → 403 (until CGI exists);
  - no `content-length` header and not chunked → 411 (the parser treats this as an empty body, so it has to be caught here).
- On an error: set `client.request.code` and `client.parser.stage = ParseStage::failed`, and skip `startBody()`. The existing `failed` branch in `client.cpp` then sends the error page and drains, the same as for a parser error.
- The 405 needs its `Allow` header, which `buildErrorResponse(code)` can't add. `buildMethodNotAllowedResponse(location)` (post_checks.cpp) takes the normal 405 error response and inserts the header after the status line, so response.cpp stays untouched (only the 411 status text is added there).

### 2. Store the upload (new upload.cpp)
- `std::string handleUpload(const Location &, const Request &)` returns the full response string.
- `Content-Type: multipart/form-data; boundary=X` (browser forms, `curl -F`): split `request.body` on `--X`. For each part, read `Content-Disposition: ... filename="..."`; the file data is the part body without its trailing `\r\n`. The end marker is `--X--`. Parts without a `filename` are form fields and are skipped. No boundary, or a missing end marker → 400.
- Any other content type (`curl --data-binary`): store the raw body. The name is the last segment of `request.gpath` after the location prefix. If there is none (POST to `/uploads/`), generate `upload_<n>`.
- Filename safety:
  - The path name is already percent-decoded and free of `..` segments (the parser checks this), but it can still contain `/`, so take the last segment only.
  - The multipart `filename="..."` comes straight from the client and is **not** checked by the parser. Keep only the part after the last `/` or `\`, and reject names that are empty, `.` or `..`. Otherwise `../../etc/x` escapes the upload directory.
- Write with `open(store + "/" + name, O_WRONLY | O_CREAT | O_EXCL, 0644)` and loop `write` until everything is written. If the file already exists, retry with a numeric suffix (`name_1`, ...). Regular files don't go through epoll.
- Responses:
  - success: `201 Created` with a plain text body listing where each file was stored (`Stored uploads/cat.png`). No `Location:` header: the URL of a stored file depends on the location's `root`, and a name with spaces would need percent-encoding;
  - upload directory missing (`stat`) or `open`/`write` fails: 500. `unlink` is not on the allowed list, so a partly written file can't be removed: close it and report the error;
  - bad multipart, or a form without any file: 400.
- All file names are checked before anything is stored, so a bad name in a form doesn't leave half of the form stored.

### 3. Wire it up (client.cpp)
- At `ParseStage::done`: if the method is POST → `handleUpload(*client.location, client.request)` (step 1 guarantees the location exists and has an upload store); otherwise the current page (GET/DELETE are separate work).
- Free memory as soon as the request is handled: `requestBuffer.clear()` and `request.body.clear()` (or `std::string().swap(...)` to really give the memory back) once the response string is built.
- Timeouts need no change. `touch()` runs on every read, so a slow but steady upload stays alive, and a stalled one is dropped after 10 s.
- Add `upload.cpp` to `SRCS` in the Makefile.

### 4. Body fixes from the parser review (agree with Haris first, see TODO.md)
- **Memory:** the body is held twice (in `requestBuffer` and in `request.body`), so a 10 MB upload uses about 20 MB per client until it is handled. That is fine for this project. Writing the body straight to the file while it arrives would avoid it, but it does not work for multipart (the file name is inside the body) and it is much more code. Keep buffering; just free both strings right after `handleUpload` (step 3). Keep `client_max_body_size` small in the config.
- **Repeated `Transfer-Encoding`:** add `transfer-encoding` to the "only once" check at `request_parser.cpp:326`, and add a test for it in `tests/test_request_parser.cpp`. Without it, `TE: gzip` followed by `TE: chunked` is accepted as chunked.
- **Draining after 413:** `drainInput()` stops after 64 KB. A client that sends a big body without waiting (no `Expect`, e.g. `nc` or some browsers) can then get an RST instead of the 413. Better: drain up to the announced `Content-Length` (capped, e.g. at 16 MB) instead of a fixed 64 KB, still bounded by the 2 s drain timeout.
- **`Expect: 100-continue` (optional):** curl sends it for bodies over 1 MB and for chunked uploads, then waits 1 s for an answer before sending the body anyway. To remove the delay: when `checkPost` accepts a request that has `expect: 100-continue`, `send` `HTTP/1.1 100 Continue\r\n\r\n` before reading the body. It is a tiny response, so one `send` without waiting for `EPOLLOUT` is acceptable; if it fails or sends only part of it, skip it and let curl's timeout handle it. If the request is rejected, the final error response is sent instead and curl never sends the body.

All of this uses only allowed functions (`recv`, `send`, `open`, `write`, `close`, `stat`/`access` to check the store directory). The body is read by the parser, so CGI can reuse `request.body` later.

## Files
Steps 1–3 are done, in new files so they don't clash with Haris's work:
- `post_checks.hpp/.cpp`: `checkPost()` and `buildMethodNotAllowedResponse()` (step 1);
- `multipart_parser.hpp/.cpp`: `isMultipartForm()`, `findBoundary()`, `parseMultipart()`, the `UploadedFile` struct;
- `upload_storage.hpp/.cpp`: `safeFileName()`, `isDirectory()`, `saveNewFile()` (never overwrites);
- `upload_handler.hpp/.cpp`: `handleUpload()`, which ties the two above together and builds the 201.

Existing files only got small hooks: client.cpp (call `checkPost` at `headers_done`, the 405 response, `handleUpload` at `done`, free the request memory), response.cpp (411 status text), Makefile (the four new files).

Step 4 is not done yet: request.cpp (drain limit) and request_parser.cpp (TE check, test in tests/test_request_parser.cpp) are Haris's files, so agree with him first. 100-continue is optional.

## Verification
`make && make test && ./webserv`, then:
- `curl -i -F "file=@some.png" http://127.0.0.1:8080/uploads/` → 201, and `cmp` the file in `uploads/` against the original
- `curl -i --data-binary @some.png http://127.0.0.1:8080/uploads/raw.png` → 201
- `curl -i -H "Transfer-Encoding: chunked" --data-binary @some.png http://127.0.0.1:8080/uploads/c.png` → 201
- the same upload twice → second file gets a suffix, first one is untouched
- 11 MB file with curl → 413 straight away; with `-H "Transfer-Encoding: chunked"` → 413 too (after the limit is passed). curl gets the response, no "connection reset"
- 11 MB body sent with `nc` (no `Expect`) → 413 arrives (checks the drain fix)
- POST to `/` → 405 with `Allow: GET`; POST without length via `nc` → 411
- `-F "file=@x;filename=../../evil"` → stored as `evil` inside `uploads/`, or rejected
- `Transfer-Encoding: gzip` + `Transfer-Encoding: chunked` via `nc` → 400
- send the headers, then the body slowly in pieces with `nc`, to exercise the partial body reads
- a 2 MB curl upload takes well under 1 s once 100-continue is in (if implemented)
- GET requests still get the current page (nothing outside POST changed)
