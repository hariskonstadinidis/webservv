# TODO: review points for Haris

## Request parser

From reviewing the request parser merged into `main` (`c56cd98`). It builds, all 134 tests pass, and live requests behave correctly. These are discussion points, most relevant first.

1. **The whole body is kept in memory twice.** It sits in `requestBuffer`, then a second copy goes into `request.body` (`parseBody` / `parseChunkData`), and the buffer is never trimmed. Fine with the default 1 MiB limit, but for uploads either keep `client_max_body_size` modest or write the body to the file as it arrives.

2. **A repeated `Transfer-Encoding` header lets the last one win.** `Transfer-Encoding: gzip` followed by `Transfer-Encoding: chunked` is accepted as chunked (200). The single header `gzip, chunked` is correctly refused with 501. Fix: treat `transfer-encoding` as "only once", like `host` and `content-length` (`request_parser.cpp:326`).

3. **No `100 Continue` support.** curl sends `Expect: 100-continue` with large or chunked uploads, then waits 1 s before sending the body anyway. A 2 MB chunked upload took 1.005 s to get its 413. Correct, just slow. Only add it if it matters.

4. **Small mismatches with the HTTP spec** (fine for the school project):
   - A full URL as the target (`GET http://x/ HTTP/1.1`) gets 400. The spec says servers must accept this form.
   - A blank line before the request line gets 400. The spec says servers should skip it.
   - Lines ending in a bare `\n` never complete, so the client hits the 10 s idle timeout and gets no response.

5. **Draining after an early error reads at most 64 KB.** When a client sends a large body anyway (no `Expect`), the server may close with unread data, and the kernel's RST can destroy the error response.

6. **`CLAUDE.md` is out of date** since the merges: the Makefile section, "no test suite", the description of `request.cpp`, `listenFd` (now `Client::listener`), and nothing yet about `request_parser` or `routing`.

## Routing (`df82a5f`)

Builds and works: the server is picked by `Host`, the location by path, and the body limit is set before `startBody()`. The config's `UNLIMITED` (the largest `size_t`) works with the parser's comparisons.

7. **`findLocation()` doesn't check that the prefix ends at a `/`.** It only checks the prefix, so `/uploadsfoo` matches the `/uploads` location (and gets its methods, body limit and upload store). Fix: after the `compare`, also require that the location path ends in `/`, or the request path is exactly as long, or the next character is `/` (`routing.cpp`, `findLocation`).

8. **No matching location falls back to the server's limit and carries on.** Should that be 404 instead? The config has no server-level `root`, so there is nothing to serve anyway.

9. **What the `upload` branch already handles, and what is still his.** The branch now has:
   - `checkPost()` (post_checks.cpp), at `headers_done`, POST only: 403 (no location, or no `upload_store`), 405 with `Allow`, 411 (no `Content-Length` and not chunked);
   - `handleGet()` (get_handler.cpp), at `done`, GET only: 404 when no location matches, 405 with `Allow` when the location doesn't allow GET, then files, index files, autoindex listings, and a 301 from `/dir` to `/dir/`.

   Still his to do:
   - redirects (`return 301 /`). Until then, a GET to a location with `return` (like `/old`) gets 404, because it has no root;
   - 405 for DELETE (DELETE itself isn't built yet);
   - 404 when no location matches, for every method at once (point 8), so `handleGet()`'s own check can go.
   - The config's `error_page` isn't used yet: every error comes from `buildErrorResponse()`, which only looks in `errors/<code>.html`.

   A rejected request can reuse the parser's `failed` branch: set `request.code` and `parser.stage = ParseStage::failed`, skip `startBody()`, and `client.cpp` sends the error page and drains. `checkPost()` does it that way, so it would be good if his checks matched (or `checkPost()` gets folded into one `checkRoute()` later).

10. **The prefix bug (point 7) also affects uploads.** Until it's fixed, a POST to `/uploadsfoo` is stored in the `/uploads` location's upload directory. The upload branch doesn't fix it, since it's in his `findLocation()`.
