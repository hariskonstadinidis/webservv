/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   request_parser.cpp                                 :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: hariskon <hariskonstadinidis@gmail.com>    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/01 15:39:45 by hariskon          #+#    #+#             */
/*   Updated: 2026/12/11 15:53:01 by hariskon         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "request_parser.hpp"

#include <cctype>
#include <limits>
#include <vector>

// ---------------------------------------------------------------------------
// shared
// ---------------------------------------------------------------------------

// Characters allowed in an HTTP "token" (methods and header names).
static const char TOKEN_CHARS[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
    "abcdefghijklmnopqrstuvwxyz"
    "0123456789"
    "!#$%&'*+-.^_`|~";

static void fail(Request &request, RequestParser &parser, int code)
{
    request.code = code;
    parser.stage = ParseStage::failed;
}

// Value of one hex digit ('0'-'9', 'a'-'f', 'A'-'F'); the caller has checked it is one.
static size_t hexValue(char c)
{
    if (isdigit(static_cast<unsigned char>(c)))
        return c - '0';
    return tolower(static_cast<unsigned char>(c)) - 'a' + 10;
}

// ---------------------------------------------------------------------------
// request line: "METHOD TARGET VERSION"
// ---------------------------------------------------------------------------

static int checkMethod(const std::string &method)
{
    if (method.empty() || method.find_first_not_of(TOKEN_CHARS) != std::string::npos)
        return 400;
    if (method == "GET" || method == "POST" || method == "DELETE")
        return 200;
    return 501;
}

// Splits "METHOD SP TARGET SP VERSION" on single spaces into exactly three parts.
// Returns false if there are fewer or more.
static bool splitRequestLine(const std::string &line, std::string &method,
    std::string &target, std::string &version)
{
    size_t first = line.find(' ');
    if (first == std::string::npos)
        return false;
    size_t second = line.find(' ', first + 1);
    if (second == std::string::npos || line.find(' ', second + 1) != std::string::npos)
        return false;

    method = line.substr(0, first);
    target = line.substr(first + 1, second - first - 1);
    version = line.substr(second + 1);
    return true;
}

// Returns the status for the target: 200 = fine, 400 = empty, not starting with '/',
// or containing control characters.
static int checkTarget(const std::string &target)
{
    if (target.empty() || target[0] != '/')
        return 400;
    for (size_t i = 0; i < target.size(); i++)
        if (static_cast<unsigned char>(target[i]) < 33 || target[i] == 127)
            return 400;
    return 200;
}

// Returns the status for the version: 200 = HTTP/1.0 or HTTP/1.1, 400 = malformed
// (not "HTTP/<digit>.<digit>"), 505 = well-formed but not a version we accept.
static int checkVersion(const std::string &version)
{
    if (version.size() != 8 || version.compare(0, 5, "HTTP/") != 0
        || !isdigit(static_cast<unsigned char>(version[5])) || version[6] != '.'
        || !isdigit(static_cast<unsigned char>(version[7])))
        return 400;
    if (version != "HTTP/1.1" && version != "HTTP/1.0")
        return 505;
    return 200;
}

// Decodes "%XX" escapes in a path: "%20" -> ' ', "%C3%A9" -> the two bytes of 'é'.
// Returns false for a broken escape ('%' not followed by two hex digits) or for an
// escaped control character (%00-%1F, %7F): %00 could cut a file name short in system
// calls, and a newline or similar has no business in a path.
static bool percentDecode(const std::string &in, std::string &out)
{
    out.clear();
    for (size_t i = 0; i < in.size(); i++)
    {
        if (in[i] != '%')
        {
            out += in[i];
            continue;
        }
        if (i + 2 >= in.size()
            || !isxdigit(static_cast<unsigned char>(in[i + 1]))
            || !isxdigit(static_cast<unsigned char>(in[i + 2])))
            return false;

        size_t value = hexValue(in[i + 1]) * 16 + hexValue(in[i + 2]);
        if (value < 32 || value == 127)
            return false;
        out += static_cast<char>(value);
        i += 2;
    }
    return true;
}

// Returns true if a decoded path has a ".." segment ("/a/../b", "/..", "/a/.."). Real
// clients never send one (browsers and curl remove them first), and joined with the
// root it could reach files outside of it, so such a path is refused instead of resolved.
// Only a segment that is exactly ".." counts: "/a..b", "/..." and "/..a" are normal names.
static bool hasDotDotSegment(const std::string &path)
{
    size_t start = 0;

    while (start <= path.size())
    {
        size_t slash = path.find('/', start);
        if (slash == std::string::npos)
            slash = path.size();
        if (path.compare(start, slash - start, "..") == 0)
            return true;
        start = slash + 1;
    }
    return false;
}

static bool hasBareLf(const std::string &buffer, size_t offset)
{
    size_t lf = buffer.find('\n', offset);

    return lf != std::string::npos && (lf == offset || buffer[lf - 1] != '\r');
}

static bool parseRequestLine(const std::string &buffer, Request &request, RequestParser &parser)
{
    if (hasBareLf(buffer, parser.offset))
    {
        fail(request, parser, 400);
        return true;
    }
    size_t end = buffer.find("\r\n", parser.offset);

    if (end == std::string::npos)
        return false;

    std::string method, target, version;
    if (!splitRequestLine(buffer.substr(parser.offset, end - parser.offset), method, target, version))
    {
        fail(request, parser, 400);
        return true;
    }

    int code = checkMethod(method);
    if (code == 200)
        code = checkTarget(target);
    if (code == 200)
        code = checkVersion(version);
    if (code != 200)
    {
        fail(request, parser, code);
        return true;
    }

    // split at the first '?': the path is decoded, the query is kept as sent
    // (split before decoding, so an encoded "%3F" stays part of the path),
    // then ".." segments are refused (after decoding, so "%2e%2e" is caught too)
    size_t question = target.find('?');
    std::string path;
    if (!percentDecode(target.substr(0, question), path) || hasDotDotSegment(path))
    {
        fail(request, parser, 400);
        return true;
    }

    size_t doubled;
    while ((doubled = path.find("//")) != std::string::npos)
        path.erase(doubled, 1);

    request.method = method;
    request.gpath = path;
    if (question == std::string::npos)
        request.query = "";
    else
        request.query = target.substr(question + 1);
    request.version = version;
    parser.offset = end + 2;
    parser.stage = ParseStage::request_header;
    return true;
}

// ---------------------------------------------------------------------------
// headers: "Name: value" lines up to the empty line
// ---------------------------------------------------------------------------

// Splits one header line "Name: value" into a lowercased name and a trimmed value.
// Returns false if the line is not a valid header:
//  - it starts with a space or tab (old "folded" continuation line, rejected by modern servers)
//  - there is no ':' or the name is empty
//  - the name has characters that are not allowed (this includes a space before the ':')
//  - the value contains control characters (tab is allowed)
static bool splitHeaderLine(const std::string &line, std::string &name, std::string &value)
{
    if (line[0] == ' ' || line[0] == '\t')
        return false;

    size_t colon = line.find(':');
    if (colon == std::string::npos || colon == 0)
        return false;

    name = line.substr(0, colon);
    if (name.find_first_not_of(TOKEN_CHARS) != std::string::npos)
        return false;
    for (size_t i = 0; i < name.size(); i++)
        name[i] = static_cast<char>(tolower(static_cast<unsigned char>(name[i])));

    size_t first = line.find_first_not_of(" \t", colon + 1);
    size_t last = line.find_last_not_of(" \t");
    if (first == std::string::npos)
        value = "";
    else
        value = line.substr(first, last - first + 1);

    for (size_t i = 0; i < value.size(); i++)
    {
        unsigned char c = static_cast<unsigned char>(value[i]);
        if ((c < 32 && c != '\t') || c == 127)
            return false;
    }
    return true;
}

// Converts a Content-Length value to a number. Returns false if it is not a plain
// non-negative decimal number (empty, sign, spaces, letters) or does not fit in size_t.
static bool parseContentLength(const std::string &text, size_t &out)
{
    if (text.empty() || text.find_first_not_of("0123456789") != std::string::npos)
        return false;

    const size_t max = std::numeric_limits<size_t>::max();
    out = 0;
    for (size_t i = 0; i < text.size(); i++)
    {
        size_t digit = text[i] - '0';
        if (out > (max - digit) / 10)   // out * 10 + digit would overflow
            return false;
        out = out * 10 + digit;
    }
    return true;
}

// Checks that need all the headers, run once at the empty line that ends them.
// Stores how the body is framed (parser.contentLength / parser.chunked).
// Returns 200 if fine, otherwise the status to fail with.
static int finishHeaders(const Request &request, RequestParser &parser)
{
    //the following vars are std::unordered_map<std::string, std::string>::const iterator
    auto host = request.headers.find("host");
    auto length = request.headers.find("content-length");
    auto encoding = request.headers.find("transfer-encoding");

    // HTTP/1.1 requires Host (HTTP/1.0 does not)
    if (request.version == "HTTP/1.1" && host == request.headers.end())
        return 400;

    // both framings at once is ambiguous (a known request smuggling trick)
    if (length != request.headers.end() && encoding != request.headers.end())
        return 400;

    if (encoding != request.headers.end())
    {
        std::string value = encoding->second;
        for (size_t i = 0; i < value.size(); i++)
            value[i] = static_cast<char>(tolower(static_cast<unsigned char>(value[i])));
        if (value != "chunked")         // any other encoding is not supported
            return 501;
        parser.chunked = true;
    }

    if (length != request.headers.end() && !parseContentLength(length->second, parser.contentLength))
        return 400;

    return 200;
}

// Stage request_header: one "Name: value" line per call, stored in request.headers.
// The empty line ends the headers.
// Returns true if it made progress (stored a header, finished the headers, or failed),
// false if it needs more bytes.
static bool parseHeaderLine(const std::string &buffer, Request &request, RequestParser &parser)
{
    if (hasBareLf(buffer, parser.offset))
    {
        fail(request, parser, 400);
        return true;
    }
    size_t end = buffer.find("\r\n", parser.offset);

    if (end == std::string::npos)   // line not finished yet (sizes are checked in parseRequest)
        return false;

    // empty line: the headers are over
    if (end == parser.offset)
    {
        parser.offset = end + 2;

        int code = finishHeaders(request, parser);
        if (code != 200)
        {
            fail(request, parser, code);
            return true;
        }
        // pause before the body: the caller routes the request, sets the body limit
        // and resumes with startBody
        parser.stage = ParseStage::headers_done;
        return true;
    }

    std::string name, value;
    if (!splitHeaderLine(buffer.substr(parser.offset, end - parser.offset), name, value))
    {
        fail(request, parser, 400);
        return true;
    }

    // these two must appear only once: two different values would be ambiguous
    if ((name == "host" || name == "content-length") && request.headers.count(name))
    {
        fail(request, parser, 400);
        return true;
    }

    request.headers[name] = value;      // any other repeated header: the last one wins
    parser.offset = end + 2;
    return true;
}

// ---------------------------------------------------------------------------
// body
// ---------------------------------------------------------------------------

void startBody(Request &request, RequestParser &parser)
{
    // the announced body is too big: refuse it before reading any of it
    if (parser.contentLength > parser.maxBodySize)
        fail(request, parser, 413);
    else if (parser.chunked)
        parser.stage = ParseStage::chunk_size;
    else if (parser.contentLength > 0)
        parser.stage = ParseStage::request_body;
    else
        parser.stage = ParseStage::done;
}

// Stage request_body: waits until contentLength bytes have arrived, then takes exactly
// that many. The bytes are raw: a "\r\n" inside the body means nothing.
// Returns true if it made progress, false if it needs more bytes.
static bool parseBody(const std::string &buffer, Request &request, RequestParser &parser)
{
    if (buffer.size() - parser.offset < parser.contentLength)
        return false;

    request.body = buffer.substr(parser.offset, parser.contentLength);
    parser.offset += parser.contentLength;
    parser.stage = ParseStage::done;
    return true;
}

// Longest chunk size line accepted ("<hex size>[;extensions]"); real ones are a few bytes.
static const size_t MAX_CHUNK_LINE = 1024;
static const size_t MAX_TRAILER_SIZE = 8192;

// Converts a chunk size line to a number: hex digits, optionally followed by
// ";extensions" (ignored). Returns false if it is not valid hex or does not fit in size_t.
static bool parseChunkSizeLine(const std::string &line, size_t &out)
{
    std::string hex = line.substr(0, line.find(';'));
    size_t last = hex.find_last_not_of(" \t");
    hex = (last == std::string::npos) ? "" : hex.substr(0, last + 1);

    if (hex.empty() || hex.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
        return false;

    const size_t max = std::numeric_limits<size_t>::max();
    out = 0;
    for (size_t i = 0; i < hex.size(); i++)
    {
        size_t digit = hexValue(hex[i]);
        if (out > (max - digit) / 16)   // out * 16 + digit would overflow
            return false;
        out = out * 16 + digit;
    }
    return true;
}

// Stage chunk_size: reads the "<hex size>\r\n" line before a chunk.
// Size 0 is the last chunk: then only trailer lines and the final empty line follow.
// Returns true if it made progress, false if it needs more bytes.
static bool parseChunkSize(const std::string &buffer, Request &request, RequestParser &parser)
{
    size_t end = buffer.find("\r\n", parser.offset);

    if (end == std::string::npos)
    {
        if (buffer.size() - parser.offset > MAX_CHUNK_LINE)
        {
            fail(request, parser, 400);
            return true;
        }
        return false;
    }

    size_t size;
    if (end - parser.offset > MAX_CHUNK_LINE
        || !parseChunkSizeLine(buffer.substr(parser.offset, end - parser.offset), size))
    {
        fail(request, parser, 400);
        return true;
    }
    parser.offset = end + 2;

    if (size == 0)
    {
        parser.stage = ParseStage::chunk_trailer;
        return true;
    }
    if (size > parser.maxBodySize - request.body.size())    // body would pass the limit
    {
        fail(request, parser, 413);
        return true;
    }
    parser.chunkSize = size;
    parser.stage = ParseStage::chunk_data;
    return true;
}

// Stage chunk_data: waits for the whole chunk plus the "\r\n" after it, appends the
// chunk to the body and goes back to chunk_size.
// Returns true if it made progress, false if it needs more bytes.
static bool parseChunkData(const std::string &buffer, Request &request, RequestParser &parser)
{
    size_t available = buffer.size() - parser.offset;
    if (available < 2 || available - 2 < parser.chunkSize)
        return false;

    if (buffer.compare(parser.offset + parser.chunkSize, 2, "\r\n") != 0)
    {
        fail(request, parser, 400);         // chunk is longer than its size said
        return true;
    }
    request.body.append(buffer, parser.offset, parser.chunkSize);
    parser.offset += parser.chunkSize + 2;
    parser.stage = ParseStage::chunk_size;
    return true;
}

// Stage chunk_trailer: after the last (size 0) chunk, skips optional trailer header
// lines until the empty line that ends the request.
// Returns true if it made progress, false if it needs more bytes.
static bool parseChunkTrailer(const std::string &buffer, Request &request, RequestParser &parser)
{
    size_t end = buffer.find("\r\n", parser.offset);

    if (end == std::string::npos)
    {
        if (buffer.size() - parser.offset > MAX_CHUNK_LINE)
        {
            fail(request, parser, 400);
            return true;
        }
        return false;
    }

    parser.trailerSize += end - parser.offset + 2;
    if (parser.trailerSize > MAX_TRAILER_SIZE)
    {
        fail(request, parser, 431);
        return true;
    }
    if (end == parser.offset)               // the final empty line
        parser.stage = ParseStage::done;
    parser.offset = end + 2;                // a trailer line is skipped, not stored
    return true;
}

// ---------------------------------------------------------------------------
// main loop
// ---------------------------------------------------------------------------

// Maximum size of the request line + headers (everything before "\r\n\r\n").
static const size_t MAX_HEADER_SIZE = 8192;

static bool headerSectionTooLarge(const std::string &buffer)
{
    size_t headerEnd = buffer.find("\r\n\r\n");

    if (headerEnd != std::string::npos)
        return headerEnd > MAX_HEADER_SIZE;
    // not complete yet: the last 3 bytes may be the start of "\r\n\r\n"
    return buffer.size() > MAX_HEADER_SIZE + 3;
}

ParseStage parseRequest(const std::string &buffer, Request &request, RequestParser &parser)
{
    bool inHeaders = parser.stage == ParseStage::request_line || parser.stage == ParseStage::request_header;
    if (inHeaders && headerSectionTooLarge(buffer))
    {
        fail(request, parser, 431);
        return parser.stage;
    }
    // run the stages until the request is finished or we are out of bytes
    while (parser.stage != ParseStage::done && parser.stage != ParseStage::failed)
    {
        bool progressed = false;

        if (parser.stage == ParseStage::request_line)
            progressed = parseRequestLine(buffer, request, parser);
        else if (parser.stage == ParseStage::request_header)
            progressed = parseHeaderLine(buffer, request, parser);
        else if (parser.stage == ParseStage::headers_done)
            return parser.stage;            // paused: the caller resumes with startBody
        else if (parser.stage == ParseStage::request_body)
            progressed = parseBody(buffer, request, parser);
        else if (parser.stage == ParseStage::chunk_size)
            progressed = parseChunkSize(buffer, request, parser);
        else if (parser.stage == ParseStage::chunk_data)
            progressed = parseChunkData(buffer, request, parser);
        else if (parser.stage == ParseStage::chunk_trailer)
            progressed = parseChunkTrailer(buffer, request, parser);

        if (!progressed)                    // the stage needs more bytes
            return parser.stage;
    }
    return parser.stage;                    // done or failed
}

void discardParsed(std::string &buffer, RequestParser &parser)
{
    bool inBody = parser.stage == ParseStage::request_body || parser.stage == ParseStage::chunk_size
        || parser.stage == ParseStage::chunk_data || parser.stage == ParseStage::chunk_trailer;

    if (!inBody || parser.offset == 0)
        return;
    buffer.erase(0, parser.offset);
    parser.offset = 0;
}
