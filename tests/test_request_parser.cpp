// Tests for the request parser (request_parser.cpp), through its public interface only:
// parseRequest() and startBody(), the same two calls client_() makes.
//
// Build and run from the project root:   make -C tests

#include "doctest.h"
#include "request_parser.hpp"

#include <ostream>
#include <sstream>
#include <string>
#include <vector>
#include <random>
#include <limits>

// ---------------------------------------------------------------------------
// helpers
// ---------------------------------------------------------------------------

static const size_t MIB = 1024 * 1024;

// lets doctest print stage names in failure messages ("failed" instead of "7")
std::ostream &operator<<(std::ostream &os, ParseStage stage)
{
    switch (stage)
    {
        case ParseStage::request_line:   return os << "request_line";
        case ParseStage::request_header: return os << "request_header";
        case ParseStage::headers_done:   return os << "headers_done";
        case ParseStage::request_body:   return os << "request_body";
        case ParseStage::chunk_size:     return os << "chunk_size";
        case ParseStage::chunk_data:     return os << "chunk_data";
        case ParseStage::chunk_trailer:  return os << "chunk_trailer";
        case ParseStage::done:           return os << "done";
        case ParseStage::failed:         return os << "failed";
    }
    return os << "?";
}

// Writes requests readably: every "\n" becomes "\r\n".
// crlf("GET / HTTP/1.1\nHost: x\n\n") == "GET / HTTP/1.1\r\nHost: x\r\n\r\n"
static std::string crlf(const std::string &text)
{
    std::string out;
    for (size_t i = 0; i < text.size(); i++)
    {
        if (text[i] == '\n')
            out += "\r\n";
        else
            out += text[i];
    }
    return out;
}

// Shows an input in a failure message with \r and \n visible (long inputs shortened).
static std::string show(const std::string &text)
{
    std::string out;
    for (size_t i = 0; i < text.size() && i < 200; i++)
    {
        if (text[i] == '\r')
            out += "\\r";
        else if (text[i] == '\n')
            out += "\\n";
        else
            out += text[i];
    }
    if (text.size() > 200)
        out += "... (" + std::to_string(text.size()) + " bytes)";
    return out;
}

struct Parsed
{
    ParseStage    stage = ParseStage::request_line;
    Request       request;
    RequestParser parser;
    bool          paused = false;   // the parser stopped at headers_done at some point
};

// Does what client_() does: appends the input to a buffer `step` bytes at a time
// (0 = all at once), like successive recv() calls, and parses after each piece.
// At headers_done it sets the body limit and resumes with startBody.
// Stops at done or failed, like client_() does.
static Parsed parse(const std::string &input, size_t step = 0, size_t limit = MIB)
{
    Parsed      result;
    std::string buffer;

    if (step == 0)
        step = input.size();
    for (size_t i = 0; i < input.size(); i += step)
    {
        buffer.append(input, i, step);
        result.stage = parseRequest(buffer, result.request, result.parser);
        if (result.stage == ParseStage::headers_done)
        {
            result.paused = true;
            result.parser.maxBodySize = limit;
            startBody(result.request, result.parser);
            result.stage = parseRequest(buffer, result.request, result.parser);
        }
        if (result.stage == ParseStage::done || result.stage == ParseStage::failed)
            break;
    }
    return result;
}

// Same, but the input arrives in exactly two pieces, split at byte `at`.
static Parsed parseSplit(const std::string &input, size_t at, size_t limit = MIB)
{
    Parsed      result;
    std::string buffer;
    std::string pieces[2] = { input.substr(0, at), input.substr(at) };

    for (int i = 0; i < 2; i++)
    {
        buffer += pieces[i];
        result.stage = parseRequest(buffer, result.request, result.parser);
        if (result.stage == ParseStage::headers_done)
        {
            result.paused = true;
            result.parser.maxBodySize = limit;
            startBody(result.request, result.parser);
            result.stage = parseRequest(buffer, result.request, result.parser);
        }
        if (result.stage == ParseStage::done || result.stage == ParseStage::failed)
            break;
    }
    return result;
}

// The input must make the parser fail with this status.
#define CHECK_FAILS(input, status)                                  \
    do {                                                            \
        std::string in_ = (input);                                  \
        Parsed p_ = parse(in_);                                     \
        INFO("input: ", show(in_));                                 \
        CHECK(p_.stage == ParseStage::failed);                      \
        CHECK(p_.request.code == (status));                         \
    } while (0)

// The input must be a complete, valid request.
#define CHECK_DONE(input)                                           \
    do {                                                            \
        std::string in_ = (input);                                  \
        Parsed p_ = parse(in_);                                     \
        INFO("input: ", show(in_));                                 \
        CHECK(p_.stage == ParseStage::done);                        \
        CHECK(p_.request.code == 200);                              \
    } while (0)

// The input must be valid so far, with the parser waiting for more bytes.
#define CHECK_WAITS(input)                                          \
    do {                                                            \
        std::string in_ = (input);                                  \
        Parsed p_ = parse(in_);                                     \
        INFO("input: ", show(in_));                                 \
        CHECK(p_.stage != ParseStage::failed);                      \
        CHECK(p_.stage != ParseStage::done);                        \
        CHECK(p_.request.code == 200);                              \
    } while (0)

// A request line followed by a valid HTTP/1.1 header section.
static std::string get(const std::string &target)
{
    return "GET " + target + " HTTP/1.1\r\nHost: x\r\n\r\n";
}

// ---------------------------------------------------------------------------
// request line: valid requests
// ---------------------------------------------------------------------------

TEST_CASE("request line: a simple GET is parsed into its parts")
{
    Parsed p = parse(crlf("GET /index.html HTTP/1.1\nHost: localhost\n\n"));

    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.code == 200);
    CHECK(p.request.method == "GET");
    CHECK(p.request.gpath == "/index.html");
    CHECK(p.request.query == "");
    CHECK(p.request.version == "HTTP/1.1");
    CHECK(p.request.body == "");
}

TEST_CASE("request line: the three supported methods")
{
    CHECK_DONE(crlf("GET / HTTP/1.1\nHost: x\n\n"));
    CHECK_DONE(crlf("POST / HTTP/1.1\nHost: x\n\n"));
    CHECK_DONE(crlf("DELETE / HTTP/1.1\nHost: x\n\n"));
}

TEST_CASE("request line: HTTP/1.0 and HTTP/1.1 are accepted")
{
    CHECK_DONE(crlf("GET / HTTP/1.0\n\n"));
    CHECK_DONE(crlf("GET / HTTP/1.1\nHost: x\n\n"));
}

TEST_CASE("request line: paths with allowed characters")
{
    CHECK_DONE(get("/"));
    CHECK_DONE(get("/a/b/c/"));
    CHECK_DONE(get("/file.with.dots.html"));
    CHECK_DONE(get("/a-b_c~d"));
    CHECK_DONE(get("/!$&'()*+,;=:@"));
    CHECK_DONE(get("//double//slashes"));
}

// ---------------------------------------------------------------------------
// request line: errors
// ---------------------------------------------------------------------------

TEST_CASE("request line: methods that are valid tokens but not supported give 501")
{
    CHECK_FAILS(crlf("PUT / HTTP/1.1\nHost: x\n\n"), 501);
    CHECK_FAILS(crlf("HEAD / HTTP/1.1\nHost: x\n\n"), 501);
    CHECK_FAILS(crlf("PATCH / HTTP/1.1\nHost: x\n\n"), 501);
    CHECK_FAILS(crlf("OPTIONS / HTTP/1.1\nHost: x\n\n"), 501);
    CHECK_FAILS(crlf("CONNECT / HTTP/1.1\nHost: x\n\n"), 501);
    CHECK_FAILS(crlf("BREW / HTTP/1.1\nHost: x\n\n"), 501);
}

TEST_CASE("request line: methods are case-sensitive")
{
    CHECK_FAILS(crlf("get / HTTP/1.1\nHost: x\n\n"), 501);
    CHECK_FAILS(crlf("Get / HTTP/1.1\nHost: x\n\n"), 501);
}

TEST_CASE("request line: a method with characters outside the token set gives 400")
{
    CHECK_FAILS(crlf("G(T / HTTP/1.1\nHost: x\n\n"), 400);
    CHECK_FAILS(crlf("GE\"T / HTTP/1.1\nHost: x\n\n"), 400);
    CHECK_FAILS(crlf("GET: / HTTP/1.1\nHost: x\n\n"), 400);
    CHECK_FAILS(std::string("G\x01T / HTTP/1.1\r\nHost: x\r\n\r\n"), 400);
}

TEST_CASE("request line: anything but exactly three parts on single spaces gives 400")
{
    CHECK_FAILS(crlf("GET\n\n"), 400);                         // one part
    CHECK_FAILS(crlf("GET /\n\n"), 400);                       // two parts
    CHECK_FAILS(crlf("GET / HTTP/1.1 extra\nHost: x\n\n"), 400);
    CHECK_FAILS(crlf("GET  / HTTP/1.1\nHost: x\n\n"), 400);     // double space
    CHECK_FAILS(crlf(" GET / HTTP/1.1\nHost: x\n\n"), 400);     // leading space
    CHECK_FAILS(crlf("GET / HTTP/1.1 \nHost: x\n\n"), 400);     // trailing space
    CHECK_FAILS(crlf("GET\t/\tHTTP/1.1\nHost: x\n\n"), 400);    // tabs are not separators
    CHECK_FAILS(crlf("GET /my file HTTP/1.1\nHost: x\n\n"), 400); // raw space in the target
}

TEST_CASE("request line: an empty line where the request line should be gives 400")
{
    CHECK_FAILS(crlf("\nGET / HTTP/1.1\nHost: x\n\n"), 400);
}

TEST_CASE("request line: a target that is not an origin path gives 400")
{
    CHECK_FAILS(get("*"), 400);
    CHECK_FAILS(get("index.html"), 400);
    CHECK_FAILS(get("http://example.com/"), 400);
    CHECK_FAILS(get("?a=1"), 400);
}

TEST_CASE("request line: control characters in the target give 400")
{
    CHECK_FAILS(get(std::string("/a\x01" "b")), 400);
    CHECK_FAILS(get(std::string("/a\x7f" "b")), 400);
    CHECK_FAILS(get(std::string("/a\tb")), 400);
    CHECK_FAILS(get(std::string("/a\rb")), 400);
}

TEST_CASE("request line: a malformed version gives 400")
{
    CHECK_FAILS(crlf("GET / http/1.1\nHost: x\n\n"), 400);
    CHECK_FAILS(crlf("GET / HTTP/1\nHost: x\n\n"), 400);
    CHECK_FAILS(crlf("GET / HTTP/1.\nHost: x\n\n"), 400);
    CHECK_FAILS(crlf("GET / HTTP/1.1.1\nHost: x\n\n"), 400);
    CHECK_FAILS(crlf("GET / HTTP/10.0\nHost: x\n\n"), 400);
    CHECK_FAILS(crlf("GET / HTTP/a.b\nHost: x\n\n"), 400);
    CHECK_FAILS(crlf("GET / HTTPS/1.1\nHost: x\n\n"), 400);
    CHECK_FAILS(crlf("GET / HTTP-1.1\nHost: x\n\n"), 400);
}

TEST_CASE("request line: a well-formed but unsupported version gives 505")
{
    CHECK_FAILS(crlf("GET / HTTP/2.0\nHost: x\n\n"), 505);
    CHECK_FAILS(crlf("GET / HTTP/3.0\nHost: x\n\n"), 505);
    CHECK_FAILS(crlf("GET / HTTP/0.9\nHost: x\n\n"), 505);
    CHECK_FAILS(crlf("GET / HTTP/1.2\nHost: x\n\n"), 505);
}

TEST_CASE("request line: checks run in order method, target, version")
{
    CHECK_FAILS(crlf("PUT / HTTP/2.0\nHost: x\n\n"), 501);     // method wins over version
    CHECK_FAILS(crlf("PUT * HTTP/1.1\nHost: x\n\n"), 501);     // method wins over target
    CHECK_FAILS(crlf("GET * HTTP/2.0\nHost: x\n\n"), 400);     // target wins over version
}

TEST_CASE("request line: errors are reported as soon as the line is complete")
{
    // no headers have been sent yet: the bad line alone is enough
    CHECK_FAILS(crlf("PUT / HTTP/1.1\n"), 501);
    CHECK_FAILS(crlf("GET / HTTP/2.0\n"), 505);
}

TEST_CASE("request line: an unfinished line waits for more bytes")
{
    CHECK_WAITS("");
    CHECK_WAITS("G");
    CHECK_WAITS("GET / HTTP/1.1");
    CHECK_WAITS("GET / HTTP/1.1\r");
    CHECK_WAITS("PUT / HTTP/2.0");      // even a bad line is only judged once it is complete
}

TEST_CASE("request line: bare \\n is not a line end, so the parser keeps waiting")
{
    // current behavior: only "\r\n" ends a line; such a request ends in a timeout or 431
    CHECK_WAITS("GET / HTTP/1.1\nHost: x\n\n");
}

// ---------------------------------------------------------------------------
// target: query split
// ---------------------------------------------------------------------------

TEST_CASE("query: the target is split at the first '?'")
{
    Parsed p = parse(get("/search?q=cats&page=2"));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.gpath == "/search");
    CHECK(p.request.query == "q=cats&page=2");

    p = parse(get("/a?b?c"));
    CHECK(p.request.gpath == "/a");
    CHECK(p.request.query == "b?c");

    p = parse(get("/index.html?"));
    CHECK(p.request.gpath == "/index.html");
    CHECK(p.request.query == "");

    p = parse(get("/?x"));
    CHECK(p.request.gpath == "/");
    CHECK(p.request.query == "x");
}

TEST_CASE("query: no '?' means an empty query")
{
    Parsed p = parse(get("/index.html"));
    CHECK(p.request.gpath == "/index.html");
    CHECK(p.request.query == "");
}

TEST_CASE("query: the query is kept exactly as sent (not decoded)")
{
    Parsed p = parse(get("/cgi?name=a%26b&x=%3D&plus=a+b"));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.query == "name=a%26b&x=%3D&plus=a+b");
}

TEST_CASE("query: escapes that would be errors in the path are left to CGI in the query")
{
    Parsed p = parse(get("/ok?a=%00&b=%G1&c=%"));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.query == "a=%00&b=%G1&c=%");
}

// ---------------------------------------------------------------------------
// target: percent-decoding
// ---------------------------------------------------------------------------

TEST_CASE("percent-decoding: escapes in the path are decoded")
{
    CHECK(parse(get("/my%20file.html")).request.gpath == "/my file.html");
    CHECK(parse(get("/%41%42%43")).request.gpath == "/ABC");
    CHECK(parse(get("/100%25.html")).request.gpath == "/100%.html");
    CHECK(parse(get("/caf%C3%A9.html")).request.gpath == "/caf\xC3\xA9.html");
    CHECK(parse(get("/caf%c3%a9.html")).request.gpath == "/caf\xC3\xA9.html");   // lowercase hex
    CHECK(parse(get("/%7e")).request.gpath == "/~");
    CHECK(parse(get("/%FF")).request.gpath == "/\xFF");
}

TEST_CASE("percent-decoding: an encoded '?' is part of the path, not a query")
{
    Parsed p = parse(get("/a%3Fb.html?x=1"));
    CHECK(p.request.gpath == "/a?b.html");
    CHECK(p.request.query == "x=1");
}

TEST_CASE("percent-decoding: '+' is not a space in a path")
{
    CHECK(parse(get("/a+b.html")).request.gpath == "/a+b.html");
}

TEST_CASE("percent-decoding: an encoded '/' becomes a real '/'")
{
    CHECK(parse(get("/a%2Fb")).request.gpath == "/a/b");
    CHECK(parse(get("/a%2F%2Fb")).request.gpath == "/a/b");      // and is normalized like one
}

TEST_CASE("percent-decoding: a decoded result is decoded only once")
{
    // %2541 is "%25" + "41" -> "%41", which must stay "%41", not become "A"
    CHECK(parse(get("/%2541")).request.gpath == "/%41");
}

TEST_CASE("percent-decoding: a broken escape gives 400")
{
    CHECK_FAILS(get("/bad%"), 400);
    CHECK_FAILS(get("/bad%2"), 400);
    CHECK_FAILS(get("/bad%G1"), 400);
    CHECK_FAILS(get("/bad%1G"), 400);
    CHECK_FAILS(get("/bad%%41"), 400);
    CHECK_FAILS(get("/bad%-1"), 400);
    CHECK_FAILS(get("/bad% 1?x"), 400);  // (the raw space already breaks the request line)
    CHECK_FAILS(get("/bad%2?x=1"), 400); // the escape is cut short by the '?'
}

TEST_CASE("percent-decoding: escaped control characters give 400")
{
    CHECK_FAILS(get("/nul%00byte"), 400);
    CHECK_FAILS(get("/a%01"), 400);
    CHECK_FAILS(get("/tab%09"), 400);
    CHECK_FAILS(get("/newline%0A"), 400);
    CHECK_FAILS(get("/cr%0d"), 400);
    CHECK_FAILS(get("/unit%1F"), 400);
    CHECK_FAILS(get("/del%7F"), 400);
    CHECK_DONE(get("/space%20"));        // 0x20 is the first allowed value
}

// ---------------------------------------------------------------------------
// target: path safety (not implemented yet)
// ---------------------------------------------------------------------------

TEST_CASE("path safety: '.' and '..' are resolved")
{
    CHECK(parse(get("/a/b/../c")).request.gpath == "/a/c");
    CHECK(parse(get("/a/./b//c")).request.gpath == "/a/b/c");
    CHECK(parse(get("/a/b/")).request.gpath == "/a/b/");
    CHECK(parse(get("/file..txt")).request.gpath == "/file..txt");
}

TEST_CASE("path safety: '..' above the root gives 400")
{
    CHECK_FAILS(get("/.."), 400);
    CHECK_FAILS(get("/../etc/passwd"), 400);
    CHECK_FAILS(get("/a/../../etc/passwd"), 400);
    CHECK_FAILS(get("/%2e%2e/etc/passwd"), 400);      // encoded dots
    CHECK_FAILS(get("/a%2F..%2F..%2Fetc"), 400);      // encoded slashes
}

TEST_CASE("path safety: '..' that stays inside the root is fine")
{
    CHECK(parse(get("/a/..")).request.gpath == "/");
    CHECK(parse(get("/a/../")).request.gpath == "/");
    CHECK(parse(get("/a/b/..")).request.gpath == "/a/");
    CHECK(parse(get("/a/b/../../c")).request.gpath == "/c");
    CHECK(parse(get("/a/../b/../c/")).request.gpath == "/c/");
    CHECK(parse(get("/a/%2e%2e/b")).request.gpath == "/b");
}

TEST_CASE("path safety: '.', empty segments and trailing slashes")
{
    CHECK(parse(get("/")).request.gpath == "/");
    CHECK(parse(get("//")).request.gpath == "/");
    CHECK(parse(get("/.")).request.gpath == "/");
    CHECK(parse(get("/./")).request.gpath == "/");
    CHECK(parse(get("/a/.")).request.gpath == "/a/");
    CHECK(parse(get("/a/./")).request.gpath == "/a/");
    CHECK(parse(get("/a//")).request.gpath == "/a/");
    CHECK(parse(get("//double//slashes")).request.gpath == "/double/slashes");
    CHECK(parse(get("/a/%2e/b")).request.gpath == "/a/b");
    CHECK(parse(get("/a/b")).request.gpath == "/a/b");
}

TEST_CASE("path safety: names that only contain dots are normal names")
{
    CHECK(parse(get("/...")).request.gpath == "/...");
    CHECK(parse(get("/..a")).request.gpath == "/..a");
    CHECK(parse(get("/a..")).request.gpath == "/a..");
    CHECK(parse(get("/.hidden")).request.gpath == "/.hidden");
    CHECK(parse(get("/a/.b/..c/")).request.gpath == "/a/.b/..c/");
}

TEST_CASE("path safety: every way of climbing above the root gives 400")
{
    CHECK_FAILS(get("/../"), 400);
    CHECK_FAILS(get("/./.."), 400);
    CHECK_FAILS(get("//.."), 400);
    CHECK_FAILS(get("/a/b/../../.."), 400);
    CHECK_FAILS(get("/a/../.."), 400);
    CHECK_FAILS(get("/%2E%2E"), 400);                 // uppercase hex
    CHECK_FAILS(get("/.%2e/x"), 400);                 // half encoded
    CHECK_FAILS(get("/%2e%2e%2f%2e%2e%2fetc"), 400);   // everything encoded
    CHECK_FAILS(get("/../etc/passwd?x=1"), 400);      // a query does not help
}

TEST_CASE("path safety: '..' in the query is left alone")
{
    Parsed p = parse(get("/cgi?file=../../etc/passwd"));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.gpath == "/cgi");
    CHECK(p.request.query == "file=../../etc/passwd");
}

TEST_CASE("path safety: table of inputs and their normalized paths")
{
    const std::pair<const char *, const char *> cases[] = {
        { "/",                      "/" },
        { "/index.html",            "/index.html" },
        { "/a/b/c",                 "/a/b/c" },
        { "/a/b/c/",                "/a/b/c/" },
        { "///",                    "/" },
        { "/a///b",                 "/a/b" },
        { "/a/b///",                "/a/b/" },
        { "/./a",                   "/a" },
        { "/././.",                 "/" },
        { "/a/./././b",             "/a/b" },
        { "/a/b/c/../..",           "/a/" },
        { "/a/b/c/../../",          "/a/" },
        { "/a/b/c/../../..",        "/" },
        { "/a/b/../b/../b/c",       "/a/b/c" },
        { "/a/../a/../a",           "/a" },
        { "/a/./../b",              "/b" },
        { "/a//../b",               "/b" },          // the empty segment is dropped, ".." removes "a"
        { "/a/b/.../c",             "/a/b/.../c" },  // "..." is a normal name
        { "/a/b/..../c",            "/a/b/..../c" },
        { "/a/b/. /c",              nullptr },       // (raw space: rejected by the request line)
        { "/%2e",                   "/" },
        { "/a/%2E%2E",              "/" },
        { "/a/%2e%2e/",             "/" },
        { "/a/b%2F..%2Fc",          "/a/c" },        // an encoded '/' acts as a separator
        { "/a%2F%2F%2Fb",           "/a/b" },
        { "/%2e%2e%2e",             "/..." },
        { "/my%20dir/../file",      "/file" },
        { "/my%20dir/./file",       "/my dir/file" },
        { "/caf%C3%A9/./x",         "/caf\xC3\xA9/x" },
    };
    for (const auto &entry : cases)
    {
        CAPTURE(entry.first);
        Parsed p = parse(get(entry.first));
        if (entry.second == nullptr)
        {
            CHECK(p.stage == ParseStage::failed);
            continue;
        }
        CHECK(p.stage == ParseStage::done);
        CHECK(p.request.gpath == entry.second);
    }
}

TEST_CASE("path safety: table of inputs that climb above the root")
{
    const char *cases[] = {
        "/..", "/../", "/../a", "/a/../..", "/a/../../b", "/a/b/../../..", "/a/./../..",
        "/./../a", "//../a", "/a//../..", "/%2e%2e", "/%2E%2e/a", "/a/%2e%2e/%2e%2e",
        "/a%2F..%2F..", "/%2F..", "/.%2E", "/%2e.", "/../../../../../../etc/passwd",
    };
    for (const char *target : cases)
    {
        CAPTURE(target);
        Parsed p = parse(get(target));
        CHECK(p.stage == ParseStage::failed);
        CHECK(p.request.code == 400);
        CHECK(p.request.gpath == "");           // nothing unsafe is ever stored
    }
}

TEST_CASE("path safety: the query keeps the original target's trailing slash rules")
{
    Parsed p = parse(get("/a/b/..?x=1"));
    CHECK(p.request.gpath == "/a/");
    CHECK(p.request.query == "x=1");

    p = parse(get("/a/./?x=/../"));
    CHECK(p.request.gpath == "/a/");
    CHECK(p.request.query == "x=/../");

    p = parse(get("/a/..?"));
    CHECK(p.request.gpath == "/");
    CHECK(p.request.query == "");
}

TEST_CASE("path safety: an encoded '?' next to dots is part of the name")
{
    CHECK(parse(get("/..%3F")).request.gpath == "/..?");
    CHECK(parse(get("/a/%3F../b")).request.gpath == "/a/?../b");
}

TEST_CASE("path safety: normalizing is stable (a normalized path stays the same)")
{
    const char *targets[] = { "/a/b/../c", "/a/./b//c/", "//x//y//", "/a/b/c/../../d/.", "/..a/b..", "/" };
    for (const char *target : targets)
    {
        CAPTURE(target);
        std::string once = parse(get(target)).request.gpath;
        std::string twice = parse(get(once)).request.gpath;
        CHECK(once == twice);
    }
}

TEST_CASE("path safety: the same result when the request line arrives byte by byte")
{
    const char *targets[] = { "/a/b/../c", "/%2e%2e/x", "/a/./b//c/", "/a/%2e%2e/" };
    for (const char *target : targets)
    {
        CAPTURE(target);
        Parsed whole = parse(get(target));
        Parsed bytes = parse(get(target), 1);
        CHECK(whole.stage == bytes.stage);
        CHECK(whole.request.code == bytes.request.code);
        CHECK(whole.request.gpath == bytes.request.gpath);
    }
}

TEST_CASE("path safety: deep and long paths")
{
    std::string deep;
    std::string expected;
    for (int i = 0; i < 500; i++)
    {
        deep += "/d" + std::to_string(i);
        expected += "/d" + std::to_string(i);
    }
    CHECK(parse(get(deep)).request.gpath == expected);

    std::string upAll = deep;
    for (int i = 0; i < 500; i++)
        upAll += "/..";
    CHECK(parse(get(upAll)).request.gpath == "/");

    CHECK_FAILS(get(upAll + "/.."), 400);           // one ".." too many
}

TEST_CASE("path safety: with a body, a bad path fails before the body is read")
{
    Parsed p = parse(crlf("POST /../x HTTP/1.1\nHost: x\nContent-Length: 5\n\nhello"));
    CHECK(p.stage == ParseStage::failed);
    CHECK(p.request.code == 400);
    CHECK_FALSE(p.paused);
    CHECK(p.request.body == "");
}

TEST_CASE("path safety: the result never contains a '..' segment or '//'")
{
    std::mt19937 random(5);
    const char *pieces[] = { "a", "b", ".", "..", "", "%2e%2e", "%2e", "%2F", "x.y" };
    for (int round = 0; round < 3000; round++)
    {
        std::string target;
        int count = 1 + random() % 8;
        for (int i = 0; i < count; i++)
            target += std::string("/") + pieces[random() % 9];

        CAPTURE(target);
        Parsed p = parse(get(target));
        if (p.stage == ParseStage::failed)
        {
            CHECK(p.request.code == 400);
            continue;
        }
        const std::string &path = p.request.gpath;
        CHECK(path[0] == '/');
        CHECK(path.find("//") == std::string::npos);
        CHECK(("/" + path + "/").find("/../") == std::string::npos);
        CHECK(("/" + path + "/").find("/./") == std::string::npos);
    }
}

// ---------------------------------------------------------------------------
// headers: valid
// ---------------------------------------------------------------------------

TEST_CASE("headers: names are lowercased, values are kept")
{
    Parsed p = parse(crlf("GET / HTTP/1.1\nHOST: LocalHost\nX-Custom-Header: Some Value\n\n"));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.headers.count("host") == 1);
    CHECK(p.request.headers["host"] == "LocalHost");
    CHECK(p.request.headers["x-custom-header"] == "Some Value");
    CHECK(p.request.headers.count("HOST") == 0);
}

TEST_CASE("headers: spaces and tabs around the value are trimmed, inside are kept")
{
    Parsed p = parse(crlf("GET / HTTP/1.1\nHost:x\nA:   spaced   \nB:\t\ttabbed\t\nC: in  side\n\n"));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.headers["host"] == "x");
    CHECK(p.request.headers["a"] == "spaced");
    CHECK(p.request.headers["b"] == "tabbed");
    CHECK(p.request.headers["c"] == "in  side");
}

TEST_CASE("headers: an empty value is allowed")
{
    Parsed p = parse(crlf("GET / HTTP/1.1\nHost: x\nX-Empty:\nX-Blank:    \n\n"));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.headers.count("x-empty") == 1);
    CHECK(p.request.headers["x-empty"] == "");
    CHECK(p.request.headers["x-blank"] == "");
}

TEST_CASE("headers: a ':' inside the value is part of the value")
{
    Parsed p = parse(crlf("GET / HTTP/1.1\nHost: localhost:8080\nX-Time: 12:30:00\n\n"));
    CHECK(p.request.headers["host"] == "localhost:8080");
    CHECK(p.request.headers["x-time"] == "12:30:00");
}

TEST_CASE("headers: all token characters are allowed in a name")
{
    Parsed p = parse(crlf("GET / HTTP/1.1\nHost: x\nA-z_0.9!#$%&'*+^`|~: v\n\n"));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.headers["a-z_0.9!#$%&'*+^`|~"] == "v");
}

TEST_CASE("headers: non-ASCII bytes in a value are accepted")
{
    Parsed p = parse("GET / HTTP/1.1\r\nHost: x\r\nX-Name: caf\xC3\xA9\r\n\r\n");
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.headers["x-name"] == "caf\xC3\xA9");
}

TEST_CASE("headers: a repeated ordinary header keeps the last value")
{
    Parsed p = parse(crlf("GET / HTTP/1.1\nHost: x\nAccept: a\naccept: b\n\n"));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.headers["accept"] == "b");
}

TEST_CASE("headers: many headers are fine while under the size limit")
{
    std::string request = "GET / HTTP/1.1\r\nHost: x\r\n";
    for (int i = 0; i < 200; i++)
        request += "X-Header-" + std::to_string(i) + ": value\r\n";
    request += "\r\n";

    Parsed p = parse(request);
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.headers.size() == 201);
    CHECK(p.request.headers["x-header-199"] == "value");
}

TEST_CASE("headers: HTTP/1.0 does not need Host, HTTP/1.1 does")
{
    CHECK_DONE(crlf("GET / HTTP/1.0\n\n"));
    CHECK_DONE(crlf("GET / HTTP/1.0\nHost: x\n\n"));
    CHECK_FAILS(crlf("GET / HTTP/1.1\n\n"), 400);
    CHECK_FAILS(crlf("GET / HTTP/1.1\nAccept: */*\n\n"), 400);
}

// ---------------------------------------------------------------------------
// headers: errors
// ---------------------------------------------------------------------------

TEST_CASE("headers: a line without ':' gives 400")
{
    CHECK_FAILS(crlf("GET / HTTP/1.1\nHost: x\nNoColonHere\n\n"), 400);
}

TEST_CASE("headers: an empty name gives 400")
{
    CHECK_FAILS(crlf("GET / HTTP/1.1\nHost: x\n: value\n\n"), 400);
}

TEST_CASE("headers: a space or tab before the ':' gives 400")
{
    CHECK_FAILS(crlf("GET / HTTP/1.1\nHost : x\n\n"), 400);
    CHECK_FAILS(crlf("GET / HTTP/1.1\nHost\t: x\n\n"), 400);
}

TEST_CASE("headers: illegal characters in a name give 400")
{
    CHECK_FAILS(crlf("GET / HTTP/1.1\nHost: x\nX(Y): v\n\n"), 400);
    CHECK_FAILS(crlf("GET / HTTP/1.1\nHost: x\nX/Y: v\n\n"), 400);
    CHECK_FAILS(crlf("GET / HTTP/1.1\nHost: x\nX Y: v\n\n"), 400);
    CHECK_FAILS(crlf("GET / HTTP/1.1\nHost: x\nX\"Y: v\n\n"), 400);
    CHECK_FAILS("GET / HTTP/1.1\r\nHost: x\r\nX\x01Y: v\r\n\r\n", 400);
    CHECK_FAILS("GET / HTTP/1.1\r\nHost: x\r\ncaf\xC3\xA9: v\r\n\r\n", 400);
}

TEST_CASE("headers: folded (continuation) lines give 400")
{
    CHECK_FAILS(crlf("GET / HTTP/1.1\nHost: x\nX-Long: part one\n part two\n\n"), 400);
    CHECK_FAILS(crlf("GET / HTTP/1.1\nHost: x\nX-Long: part one\n\tpart two\n\n"), 400);
}

TEST_CASE("headers: control characters in a value give 400 (tab is allowed)")
{
    CHECK_FAILS("GET / HTTP/1.1\r\nHost: x\r\nX: a\x01" "b\r\n\r\n", 400);
    CHECK_FAILS("GET / HTTP/1.1\r\nHost: x\r\nX: a\x7f" "b\r\n\r\n", 400);
    CHECK_FAILS("GET / HTTP/1.1\r\nHost: x\r\nX: a\rb\r\n\r\n", 400);     // bare CR (smuggling)
    CHECK_FAILS("GET / HTTP/1.1\r\nHost: x\r\nX: a\nb\r\n\r\n", 400);     // bare LF (smuggling)
    const char withNul[] = "GET / HTTP/1.1\r\nHost: x\r\nX: a\0b\r\n\r\n";
    CHECK_FAILS(std::string(withNul, sizeof(withNul) - 1), 400);
    CHECK_DONE("GET / HTTP/1.1\r\nHost: x\r\nX: a\tb\r\n\r\n");
}

TEST_CASE("headers: a second Host gives 400, also with different case or the same value")
{
    CHECK_FAILS(crlf("GET / HTTP/1.1\nHost: a\nHost: b\n\n"), 400);
    CHECK_FAILS(crlf("GET / HTTP/1.1\nHost: a\nhost: a\n\n"), 400);
}

TEST_CASE("headers: a second Content-Length gives 400, even with the same value")
{
    CHECK_FAILS(crlf("POST / HTTP/1.1\nHost: x\nContent-Length: 5\nContent-Length: 6\n\nhello"), 400);
    CHECK_FAILS(crlf("POST / HTTP/1.1\nHost: x\nContent-Length: 5\ncontent-length: 5\n\nhello"), 400);
}

TEST_CASE("headers: an error is reported at the bad line, before the headers end")
{
    CHECK_FAILS(crlf("GET / HTTP/1.1\nHost: x\nBad Name: v\n"), 400);
    CHECK_FAILS(crlf("GET / HTTP/1.1\nHost: a\nHost: b\n"), 400);
}

TEST_CASE("headers: unfinished header lines wait for more bytes")
{
    CHECK_WAITS(crlf("GET / HTTP/1.1\n"));
    CHECK_WAITS(crlf("GET / HTTP/1.1\nHost: x"));
    CHECK_WAITS(crlf("GET / HTTP/1.1\nHost: x\n"));
    CHECK_WAITS(crlf("GET / HTTP/1.1\nHost: x\n") + "\r");
    CHECK_WAITS(crlf("GET / HTTP/1.1\nBad Name"));      // judged only once the line is complete
}

// ---------------------------------------------------------------------------
// header section size (431)
// ---------------------------------------------------------------------------

// Builds a request whose header section (everything before "\r\n\r\n") is exactly `size` bytes.
static std::string headerSectionOfSize(size_t size)
{
    std::string start = "GET / HTTP/1.1\r\nHost: x\r\nX: ";
    return start + std::string(size - start.size(), 'a') + "\r\n\r\n";
}

TEST_CASE("header size: up to 8192 bytes is accepted, 8193 gives 431")
{
    CHECK(headerSectionOfSize(8192).find("\r\n\r\n") == 8192);
    CHECK_DONE(headerSectionOfSize(8000));
    CHECK_DONE(headerSectionOfSize(8192));
    CHECK_FAILS(headerSectionOfSize(8193), 431);
    CHECK_FAILS(headerSectionOfSize(20000), 431);
}

TEST_CASE("header size: a long request line alone gives 431")
{
    CHECK_FAILS(get("/" + std::string(9000, 'a')), 431);
}

TEST_CASE("header size: 431 comes as soon as the limit is passed, without waiting for the end")
{
    // no "\r\n" and no "\r\n\r\n" yet: the client could keep sending forever
    CHECK_FAILS("GET /" + std::string(9000, 'a'), 431);
    CHECK_FAILS("GET / HTTP/1.1\r\nHost: x\r\nX: " + std::string(9000, 'a'), 431);
    // without any "\r\n\r\n", 3 bytes of slack are allowed (they could be its start)
    CHECK_WAITS(std::string(8195, 'G'));
    CHECK_FAILS(std::string(8196, 'G'), 431);
}

TEST_CASE("header size: arriving byte by byte, 431 comes at the 8193rd byte")
{
    std::string input = "GET / HTTP/1.1\r\nHost: x\r\nX: " + std::string(9000, 'a');
    Parsed p = parse(input, 1);
    CHECK(p.stage == ParseStage::failed);
    CHECK(p.request.code == 431);
}

TEST_CASE("header size: the body does not count toward the header limit")
{
    std::string body(20000, 'b');
    Parsed p = parse("POST / HTTP/1.1\r\nHost: x\r\nContent-Length: 20000\r\n\r\n" + body);
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == body);

    // headers just under the limit plus a body over it
    std::string request = headerSectionOfSize(8192);
    request.insert(request.find("X: "), "Content-Length: 3000\r\n");
    request.erase(request.find("\r\n\r\n") - 22, 22);         // keep the section at 8192
    CHECK(request.find("\r\n\r\n") == 8192);
    p = parse(request + std::string(3000, 'b'));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body.size() == 3000);
}

// ---------------------------------------------------------------------------
// end of headers: body framing
// ---------------------------------------------------------------------------

TEST_CASE("framing: Transfer-Encoding together with Content-Length gives 400")
{
    CHECK_FAILS(crlf("POST / HTTP/1.1\nHost: x\nContent-Length: 5\nTransfer-Encoding: chunked\n\n"), 400);
    CHECK_FAILS(crlf("POST / HTTP/1.1\nHost: x\nTransfer-Encoding: chunked\nContent-Length: 5\n\n"), 400);
}

TEST_CASE("framing: Transfer-Encoding chunked is case-insensitive")
{
    CHECK(parse(crlf("POST / HTTP/1.1\nHost: x\nTransfer-Encoding: chunked\n\n0\n\n")).stage == ParseStage::done);
    CHECK(parse(crlf("POST / HTTP/1.1\nHost: x\nTransfer-Encoding: Chunked\n\n0\n\n")).stage == ParseStage::done);
    CHECK(parse(crlf("POST / HTTP/1.1\nHost: x\ntransfer-encoding: CHUNKED\n\n0\n\n")).stage == ParseStage::done);
}

TEST_CASE("framing: any other Transfer-Encoding gives 501")
{
    CHECK_FAILS(crlf("POST / HTTP/1.1\nHost: x\nTransfer-Encoding: gzip\n\n"), 501);
    CHECK_FAILS(crlf("POST / HTTP/1.1\nHost: x\nTransfer-Encoding: gzip, chunked\n\n"), 501);
    CHECK_FAILS(crlf("POST / HTTP/1.1\nHost: x\nTransfer-Encoding: chunked, chunked\n\n"), 501);
    CHECK_FAILS(crlf("POST / HTTP/1.1\nHost: x\nTransfer-Encoding: identity\n\n"), 501);
    CHECK_FAILS(crlf("POST / HTTP/1.1\nHost: x\nTransfer-Encoding:\n\n"), 501);
}

TEST_CASE("framing: valid Content-Length values")
{
    Parsed p = parse(crlf("POST / HTTP/1.1\nHost: x\nContent-Length: 0\n\n"));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.parser.contentLength == 0);

    p = parse(crlf("POST / HTTP/1.1\nHost: x\nContent-Length: 005\n\nhello"));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == "hello");

    p = parse(crlf("POST / HTTP/1.1\nHost: x\nContent-Length:    5   \n\nhello"));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == "hello");
}

TEST_CASE("framing: invalid Content-Length values give 400")
{
    const char *values[] = { "", "-5", "+5", "5a", "a5", "1 2", "0x10", "1.5", "5,5", "five",
                             "99999999999999999999999999" };
    for (const char *value : values)
    {
        CAPTURE(value);
        CHECK_FAILS(crlf("POST / HTTP/1.1\nHost: x\nContent-Length: " + std::string(value) + "\n\n"), 400);
    }
}

TEST_CASE("framing: the largest size_t Content-Length parses, then hits the body limit (413)")
{
    CHECK_FAILS(crlf("POST / HTTP/1.1\nHost: x\nContent-Length: 18446744073709551615\n\n"), 413);
    CHECK_FAILS(crlf("POST / HTTP/1.1\nHost: x\nContent-Length: 18446744073709551616\n\n"), 400);
}

// ---------------------------------------------------------------------------
// headers_done pause and startBody
// ---------------------------------------------------------------------------

TEST_CASE("pause: the parser stops at headers_done and stays there until startBody")
{
    std::string buffer = crlf("POST / HTTP/1.1\nHost: x\nContent-Length: 5\n\nhello");
    Request request;
    RequestParser parser;

    CHECK(parseRequest(buffer, request, parser) == ParseStage::headers_done);
    CHECK(request.body == "");
    CHECK(buffer.substr(parser.offset) == "hello");     // offset is at the body

    // calling again without startBody does not move on
    CHECK(parseRequest(buffer, request, parser) == ParseStage::headers_done);
    CHECK(request.body == "");

    startBody(request, parser);
    CHECK(parser.stage == ParseStage::request_body);
    CHECK(parseRequest(buffer, request, parser) == ParseStage::done);
    CHECK(request.body == "hello");
}

TEST_CASE("pause: every request passes through headers_done, also without a body")
{
    CHECK(parse(get("/")).paused);
    CHECK(parse(crlf("POST / HTTP/1.1\nHost: x\nContent-Length: 1\n\na")).paused);
    CHECK(parse(crlf("POST / HTTP/1.1\nHost: x\nTransfer-Encoding: chunked\n\n0\n\n")).paused);
}

TEST_CASE("pause: header errors fail before the pause")
{
    CHECK_FALSE(parse(crlf("GET / HTTP/1.1\n\n")).paused);
    CHECK_FALSE(parse(crlf("POST / HTTP/1.1\nHost: x\nTransfer-Encoding: gzip\n\n")).paused);
}

TEST_CASE("startBody: picks the next stage from the framing")
{
    SUBCASE("no body -> done")
    {
        Request request;
        RequestParser parser;
        parser.stage = ParseStage::headers_done;
        startBody(request, parser);
        CHECK(parser.stage == ParseStage::done);
    }
    SUBCASE("Content-Length -> request_body")
    {
        Request request;
        RequestParser parser;
        parser.stage = ParseStage::headers_done;
        parser.contentLength = 10;
        startBody(request, parser);
        CHECK(parser.stage == ParseStage::request_body);
    }
    SUBCASE("chunked -> chunk_size")
    {
        Request request;
        RequestParser parser;
        parser.stage = ParseStage::headers_done;
        parser.chunked = true;
        startBody(request, parser);
        CHECK(parser.stage == ParseStage::chunk_size);
    }
    SUBCASE("Content-Length over maxBodySize -> failed 413")
    {
        Request request;
        RequestParser parser;
        parser.stage = ParseStage::headers_done;
        parser.contentLength = 11;
        parser.maxBodySize = 10;
        startBody(request, parser);
        CHECK(parser.stage == ParseStage::failed);
        CHECK(request.code == 413);
    }
}

// ---------------------------------------------------------------------------
// Content-Length body
// ---------------------------------------------------------------------------

TEST_CASE("body: exactly Content-Length bytes are taken")
{
    Parsed p = parse(crlf("POST /upload HTTP/1.1\nHost: x\nContent-Length: 5\n\nhello"));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == "hello");
    CHECK(p.request.method == "POST");
    CHECK(p.request.gpath == "/upload");
}

TEST_CASE("body: bytes after the body are left in the buffer (pipelining)")
{
    std::string first = crlf("POST / HTTP/1.1\nHost: x\nContent-Length: 5\n\nhello");
    std::string second = get("/next");
    std::string buffer = first + second;

    Request request;
    RequestParser parser;
    CHECK(parseRequest(buffer, request, parser) == ParseStage::headers_done);
    startBody(request, parser);
    CHECK(parseRequest(buffer, request, parser) == ParseStage::done);
    CHECK(request.body == "hello");
    CHECK(parser.offset == first.size());
    CHECK(buffer.substr(parser.offset) == second);
}

TEST_CASE("body: the body is raw bytes, CRLF and NUL inside mean nothing")
{
    std::string body("a\r\n\r\nb\0c\xff", 9);
    Parsed p = parse(crlf("POST / HTTP/1.1\nHost: x\nContent-Length: 9\n\n") + body);
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == body);
    CHECK(p.request.body.size() == 9);
}

TEST_CASE("body: a body that looks like a request is just body")
{
    std::string body = get("/inner");
    Parsed p = parse(crlf("POST / HTTP/1.1\nHost: x\nContent-Length: ")
                     + std::to_string(body.size()) + "\r\n\r\n" + body);
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == body);
    CHECK(p.request.gpath == "/");
}

TEST_CASE("body: an incomplete body waits")
{
    CHECK_WAITS(crlf("POST / HTTP/1.1\nHost: x\nContent-Length: 5\n\n"));
    CHECK_WAITS(crlf("POST / HTTP/1.1\nHost: x\nContent-Length: 5\n\nhell"));

    Parsed p = parse(crlf("POST / HTTP/1.1\nHost: x\nContent-Length: 5\n\nhel"));
    CHECK(p.stage == ParseStage::request_body);
    CHECK(p.request.body == "");            // nothing is stored until the body is complete
}

TEST_CASE("body: without Content-Length or chunked there is no body, extra bytes are ignored")
{
    Parsed p = parse(crlf("POST / HTTP/1.1\nHost: x\n\nunexpected"));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == "");
}

TEST_CASE("body: GET and DELETE bodies are read like any other (the parser ignores the method)")
{
    Parsed p = parse(crlf("GET / HTTP/1.1\nHost: x\nContent-Length: 3\n\nabc"));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == "abc");

    p = parse(crlf("DELETE /f HTTP/1.1\nHost: x\nContent-Length: 3\n\nabc"));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == "abc");
}

TEST_CASE("body: a large body arrives in many pieces")
{
    std::string body(500000, 'x');
    for (size_t i = 0; i < body.size(); i += 997)
        body[i] = static_cast<char>('a' + i % 26);
    Parsed p = parse("POST / HTTP/1.1\r\nHost: x\r\nContent-Length: 500000\r\n\r\n" + body, 4096);
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == body);
}

// ---------------------------------------------------------------------------
// body size limit (413)
// ---------------------------------------------------------------------------

TEST_CASE("limit: Content-Length at the limit is fine, one more gives 413")
{
    std::string request = crlf("POST / HTTP/1.1\nHost: x\nContent-Length: 10\n\n") + "0123456789";

    Parsed p = parse(request, 0, 10);
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == "0123456789");

    p = parse(request, 0, 9);
    CHECK(p.stage == ParseStage::failed);
    CHECK(p.request.code == 413);
}

TEST_CASE("limit: 413 for Content-Length comes before any body byte arrives")
{
    Parsed p = parse(crlf("POST / HTTP/1.1\nHost: x\nContent-Length: 2000000\n\n"));
    CHECK(p.stage == ParseStage::failed);
    CHECK(p.request.code == 413);
}

TEST_CASE("limit: the default limit is 1 MiB")
{
    RequestParser parser;
    CHECK(parser.maxBodySize == MIB);
}

TEST_CASE("limit: a limit of 0 allows only an empty body")
{
    CHECK(parse(crlf("POST / HTTP/1.1\nHost: x\nContent-Length: 0\n\n"), 0, 0).stage == ParseStage::done);
    CHECK(parse(get("/"), 0, 0).stage == ParseStage::done);

    Parsed p = parse(crlf("POST / HTTP/1.1\nHost: x\nContent-Length: 1\n\na"), 0, 0);
    CHECK(p.request.code == 413);

    p = parse(crlf("POST / HTTP/1.1\nHost: x\nTransfer-Encoding: chunked\n\n1\na\n0\n\n"), 0, 0);
    CHECK(p.request.code == 413);
}

TEST_CASE("limit: chunked bodies are limited by their total size")
{
    std::string request = crlf("POST / HTTP/1.1\nHost: x\nTransfer-Encoding: chunked\n\n"
                               "5\nhello\n6\n world\n0\n\n");

    Parsed p = parse(request, 0, 11);
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == "hello world");

    p = parse(request, 0, 10);
    CHECK(p.stage == ParseStage::failed);
    CHECK(p.request.code == 413);
}

TEST_CASE("limit: an oversized chunk gives 413 from its size line, before its data arrives")
{
    Parsed p = parse(crlf("POST / HTTP/1.1\nHost: x\nTransfer-Encoding: chunked\n\n200000\n"));
    CHECK(p.stage == ParseStage::failed);
    CHECK(p.request.code == 413);
}

// ---------------------------------------------------------------------------
// chunked body
// ---------------------------------------------------------------------------

static const std::string CHUNKED = "POST / HTTP/1.1\r\nHost: x\r\nTransfer-Encoding: chunked\r\n\r\n";

TEST_CASE("chunked: chunks are joined into the body")
{
    Parsed p = parse(CHUNKED + crlf("5\nhello\n6\n world\n0\n\n"));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == "hello world");
}

TEST_CASE("chunked: only the last chunk means an empty body")
{
    Parsed p = parse(CHUNKED + crlf("0\n\n"));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == "");
}

TEST_CASE("chunked: sizes are hex, upper or lower case, with leading zeros")
{
    CHECK(parse(CHUNKED + crlf("A\n0123456789\n0\n\n")).request.body == "0123456789");
    CHECK(parse(CHUNKED + crlf("a\n0123456789\n0\n\n")).request.body == "0123456789");
    CHECK(parse(CHUNKED + crlf("0005\nhello\n0\n\n")).request.body == "hello");
    CHECK(parse(CHUNKED + crlf("5\nhello\n000\n\n")).stage == ParseStage::done);

    std::string big(0x1F, 'z');
    CHECK(parse(CHUNKED + "1f\r\n" + big + "\r\n0\r\n\r\n").request.body == big);
    CHECK(parse(CHUNKED + "1F\r\n" + big + "\r\n0\r\n\r\n").request.body == big);
}

TEST_CASE("chunked: chunk extensions after ';' are ignored")
{
    CHECK(parse(CHUNKED + crlf("5;name=value\nhello\n0\n\n")).request.body == "hello");
    CHECK(parse(CHUNKED + crlf("5;a;b=\"c\"\nhello\n0;last\n\n")).request.body == "hello");
    CHECK(parse(CHUNKED + crlf("5 ;x\nhello\n0\n\n")).request.body == "hello");
    CHECK(parse(CHUNKED + crlf("5\t;x\nhello\n0\n\n")).request.body == "hello");
}

TEST_CASE("chunked: trailer lines after the last chunk are skipped, not stored")
{
    Parsed p = parse(CHUNKED + crlf("5\nhello\n0\nX-Checksum: abc\nX-Other: 1\n\n"));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == "hello");
    CHECK(p.request.headers.count("x-checksum") == 0);
}

TEST_CASE("chunked: chunk data is raw, CRLF inside a chunk means nothing")
{
    std::string data("a\r\nb\r\n\r\n\0z", 10);
    Parsed p = parse(CHUNKED + "a\r\n" + data + "\r\n0\r\n\r\n");
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == data);
}

TEST_CASE("chunked: data that looks like a size line is just data")
{
    Parsed p = parse(CHUNKED + crlf("3\n0\n\n0\n\n"));   // a 3-byte chunk "0\r\n", then the real last chunk
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == "0\r\n");
}

TEST_CASE("chunked: many small chunks")
{
    std::string request = CHUNKED;
    std::string expected;
    for (int i = 0; i < 1000; i++)
    {
        std::string piece = std::to_string(i % 10);
        request += "1\r\n" + piece + "\r\n";
        expected += piece;
    }
    request += "0\r\n\r\n";

    Parsed p = parse(request);
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == expected);
}

TEST_CASE("chunked: bytes after the final empty line are left in the buffer")
{
    std::string first = CHUNKED + crlf("5\nhello\n0\n\n");
    std::string buffer = first + get("/next");

    Request request;
    RequestParser parser;
    CHECK(parseRequest(buffer, request, parser) == ParseStage::headers_done);
    startBody(request, parser);
    CHECK(parseRequest(buffer, request, parser) == ParseStage::done);
    CHECK(parser.offset == first.size());
}

TEST_CASE("chunked: invalid size lines give 400")
{
    const char *lines[] = { "", "zz", "g", "-5", "+5", "0x5", " 5", ";ext", "5 5", "5\x01" };
    for (const char *line : lines)
    {
        CAPTURE(line);
        CHECK_FAILS(CHUNKED + line + "\r\nhello\r\n0\r\n\r\n", 400);
    }
}

TEST_CASE("chunked: a size that does not fit in size_t gives 400")
{
    CHECK_FAILS(CHUNKED + "fffffffffffffffff\r\nx\r\n0\r\n\r\n", 400);
    CHECK_FAILS(CHUNKED + "10000000000000000\r\nx\r\n0\r\n\r\n", 400);
}

TEST_CASE("chunked: a chunk longer or shorter than its size gives 400")
{
    CHECK_FAILS(CHUNKED + crlf("3\nhello\n0\n\n"), 400);     // longer: no CRLF after 3 bytes
    CHECK_FAILS(CHUNKED + crlf("7\nhello\n0\n\n"), 400);     // shorter: eats the CRLF, then "0\r"
    CHECK_FAILS(CHUNKED + "5\r\nhelloXY0\r\n\r\n", 400);       // missing CRLF after the data
    CHECK_FAILS(CHUNKED + "5\r\nhello\n\r0\r\n\r\n", 400);     // wrong line end after the data
}

TEST_CASE("chunked: a size line over 1024 bytes gives 400, even without its CRLF")
{
    CHECK_FAILS(CHUNKED + "5;" + std::string(2000, 'x') + "\r\nhello\r\n0\r\n\r\n", 400);
    CHECK_FAILS(CHUNKED + "5;" + std::string(2000, 'x'), 400);
    CHECK_FAILS(CHUNKED + std::string(2000, '0') + "5\r\nhello\r\n0\r\n\r\n", 400);
}

TEST_CASE("chunked: a trailer line over 1024 bytes gives 400")
{
    CHECK_FAILS(CHUNKED + "0\r\nX: " + std::string(2000, 'x'), 400);
}

TEST_CASE("chunked: unfinished chunked bodies wait")
{
    CHECK_WAITS(CHUNKED);
    CHECK_WAITS(CHUNKED + "5");
    CHECK_WAITS(CHUNKED + "5\r\n");
    CHECK_WAITS(CHUNKED + "5\r\nhel");
    CHECK_WAITS(CHUNKED + "5\r\nhello");
    CHECK_WAITS(CHUNKED + "5\r\nhello\r");
    CHECK_WAITS(CHUNKED + "5\r\nhello\r\n");
    CHECK_WAITS(CHUNKED + "5\r\nhello\r\n0\r\n");
    CHECK_WAITS(CHUNKED + "5\r\nhello\r\n0\r\nX-Trailer: 1\r\n");

    CHECK(parse(CHUNKED + "5\r\nhel").stage == ParseStage::chunk_data);
    CHECK(parse(CHUNKED + "5\r\nhello\r\n0\r\n").stage == ParseStage::chunk_trailer);
}

TEST_CASE("chunked: chunks already received stay in the body while the rest arrives")
{
    Parsed p = parse(CHUNKED + "5\r\nhello\r\n6\r\n wo");
    CHECK(p.stage == ParseStage::chunk_data);
    CHECK(p.request.body == "hello");
}

TEST_CASE("chunked: a large chunked body arrives in many pieces")
{
    std::string body;
    std::string request = CHUNKED;
    for (int i = 0; i < 50; i++)
    {
        std::string chunk(4000 + i, static_cast<char>('a' + i % 26));
        std::ostringstream size;
        size << std::hex << chunk.size();
        request += size.str() + "\r\n" + chunk + "\r\n";
        body += chunk;
    }
    request += "0\r\n\r\n";

    Parsed p = parse(request, 1500);
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == body);
}

// ---------------------------------------------------------------------------
// incremental parsing: the result must not depend on how the bytes arrive
// ---------------------------------------------------------------------------

static std::vector<std::string> validRequests()
{
    return {
        get("/index.html?x=1"),
        crlf("GET / HTTP/1.0\n\n"),
        crlf("GET /a%20b HTTP/1.1\nHost: x\nAccept: */*\nUser-Agent: test\n\n"),
        crlf("DELETE /file HTTP/1.1\nHost: x\n\n"),
        crlf("POST /up HTTP/1.1\nHost: x\nContent-Length: 12\n\n") + "hello\r\nworld",
        CHUNKED + crlf("5\nhello\n6;ext=1\n world\n0\nX-T: 1\n\n"),
        CHUNKED + crlf("0\n\n"),
    };
}

TEST_CASE("incremental: the same result whether the request arrives at once or byte by byte")
{
    for (const std::string &request : validRequests())
    {
        INFO("request: ", show(request));
        Parsed whole = parse(request);
        REQUIRE(whole.stage == ParseStage::done);

        for (size_t step = 1; step <= 7; step++)
        {
            CAPTURE(step);
            Parsed pieces = parse(request, step);
            CHECK(pieces.stage == ParseStage::done);
            CHECK(pieces.request.method == whole.request.method);
            CHECK(pieces.request.gpath == whole.request.gpath);
            CHECK(pieces.request.query == whole.request.query);
            CHECK(pieces.request.version == whole.request.version);
            CHECK(pieces.request.headers == whole.request.headers);
            CHECK(pieces.request.body == whole.request.body);
            CHECK(pieces.parser.offset == request.size());
        }
    }
}

TEST_CASE("incremental: the same result for every possible split into two recv() calls")
{
    for (const std::string &request : validRequests())
    {
        INFO("request: ", show(request));
        Parsed whole = parse(request);

        for (size_t at = 0; at <= request.size(); at++)
        {
            CAPTURE(at);
            Parsed split = parseSplit(request, at);
            CHECK(split.stage == ParseStage::done);
            CHECK(split.request.headers == whole.request.headers);
            CHECK(split.request.body == whole.request.body);
            CHECK(split.request.gpath == whole.request.gpath);
        }
    }
}

TEST_CASE("incremental: no prefix of a valid request is ever done or failed")
{
    for (const std::string &request : validRequests())
    {
        INFO("request: ", show(request));
        for (size_t length = 0; length < request.size(); length++)
        {
            CAPTURE(length);
            Parsed p = parse(request.substr(0, length));
            CHECK(p.stage != ParseStage::done);
            CHECK(p.stage != ParseStage::failed);
        }
    }
}

TEST_CASE("incremental: errors are found the same way byte by byte")
{
    const std::pair<std::string, int> bad[] = {
        { crlf("PUT / HTTP/1.1\nHost: x\n\n"), 501 },
        { crlf("GET / HTTP/2.0\nHost: x\n\n"), 505 },
        { crlf("GET /%zz HTTP/1.1\nHost: x\n\n"), 400 },
        { crlf("GET / HTTP/1.1\nBad Name: v\n\n"), 400 },
        { crlf("GET / HTTP/1.1\n\n"), 400 },
        { crlf("POST / HTTP/1.1\nHost: x\nContent-Length: 2000000\n\n"), 413 },
        { CHUNKED + crlf("3\nhello\n0\n\n"), 400 },
        { CHUNKED + crlf("zz\n"), 400 },
    };
    for (const auto &entry : bad)
    {
        INFO("request: ", show(entry.first));
        for (size_t step = 1; step <= 3; step++)
        {
            CAPTURE(step);
            Parsed p = parse(entry.first, step);
            CHECK(p.stage == ParseStage::failed);
            CHECK(p.request.code == entry.second);
        }
    }
}

TEST_CASE("incremental: calling parseRequest again after done or failed changes nothing")
{
    std::string buffer = get("/a");
    Request request;
    RequestParser parser;
    parseRequest(buffer, request, parser);
    startBody(request, parser);
    REQUIRE(parseRequest(buffer, request, parser) == ParseStage::done);
    size_t offset = parser.offset;
    CHECK(parseRequest(buffer, request, parser) == ParseStage::done);
    CHECK(parser.offset == offset);
    CHECK(request.gpath == "/a");

    std::string bad = crlf("PUT / HTTP/1.1\n");
    Request badRequest;
    RequestParser badParser;
    REQUIRE(parseRequest(bad, badRequest, badParser) == ParseStage::failed);
    CHECK(parseRequest(bad, badRequest, badParser) == ParseStage::failed);
    CHECK(badRequest.code == 501);
}

// ---------------------------------------------------------------------------
// more edge cases: request line
// ---------------------------------------------------------------------------

TEST_CASE("request line: a failed request line leaves the Request fields empty")
{
    Parsed p = parse(crlf("PUT /x HTTP/1.1\nHost: x\n\n"));
    CHECK(p.stage == ParseStage::failed);
    CHECK(p.request.method == "");
    CHECK(p.request.gpath == "");
    CHECK(p.request.version == "");
    CHECK(p.request.headers.empty());
}

TEST_CASE("request line: a stray CR before the line end gives 400")
{
    CHECK_FAILS("GET / HTTP/1.1\r\r\nHost: x\r\n\r\n", 400);
    CHECK_FAILS("GET /\r HTTP/1.1\r\nHost: x\r\n\r\n", 400);
}

TEST_CASE("request line: NUL bytes in the request line give 400")
{
    const char inMethod[] = "G\0T / HTTP/1.1\r\nHost: x\r\n\r\n";
    const char inTarget[] = "GET /a\0b HTTP/1.1\r\nHost: x\r\n\r\n";
    const char inVersion[] = "GET / HTTP/1\0001\r\nHost: x\r\n\r\n";
    CHECK_FAILS(std::string(inMethod, sizeof(inMethod) - 1), 400);
    CHECK_FAILS(std::string(inTarget, sizeof(inTarget) - 1), 400);
    CHECK_FAILS(std::string(inVersion, sizeof(inVersion) - 1), 400);
}

TEST_CASE("request line: raw bytes above 127 in the target are accepted (lenient, current behavior)")
{
    Parsed p = parse(get("/caf\xC3\xA9"));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.gpath == "/caf\xC3\xA9");
}

TEST_CASE("request line: a long query counts toward the 431 limit")
{
    CHECK_FAILS(get("/search?q=" + std::string(9000, 'a')), 431);
}

TEST_CASE("request line: the version is checked exactly, no lookalikes")
{
    CHECK_FAILS(crlf("GET / HTTP/1.1x\nHost: x\n\n"), 400);
    CHECK_FAILS(crlf("GET / HTTP/ 1.1\nHost: x\n\n"), 400);
    CHECK_FAILS(crlf("GET / HTTP\\1.1\nHost: x\n\n"), 400);
    CHECK_FAILS(crlf("GET / \nHost: x\n\n"), 400);              // empty version
    CHECK_FAILS(crlf("GET  HTTP/1.1\nHost: x\n\n"), 400);       // empty target
}

// ---------------------------------------------------------------------------
// more edge cases: headers
// ---------------------------------------------------------------------------

TEST_CASE("headers: a line of only whitespace is a folded line (400), not the end of headers")
{
    CHECK_FAILS(crlf("GET / HTTP/1.1\nHost: x\n   \n\n"), 400);
    CHECK_FAILS(crlf("GET / HTTP/1.1\nHost: x\n\t\n\n"), 400);
}

TEST_CASE("headers: a stray CR at the end of a value gives 400")
{
    CHECK_FAILS("GET / HTTP/1.1\r\nHost: x\r\nX: a\r\r\n\r\n", 400);
}

TEST_CASE("headers: an empty Host is accepted (current behavior: only its presence is checked)")
{
    Parsed p = parse(crlf("GET / HTTP/1.1\nHost:\n\n"));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.headers["host"] == "");
}

TEST_CASE("headers: values of Transfer-Encoding and Content-Length are trimmed before checking")
{
    Parsed p = parse("POST / HTTP/1.1\r\nHost: x\r\nTransfer-Encoding: \t chunked \t\r\n\r\n0\r\n\r\n");
    CHECK(p.stage == ParseStage::done);

    p = parse("POST / HTTP/1.1\r\nHost: x\r\nContent-Length:\t3\t\r\n\r\nabc");
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == "abc");
}

TEST_CASE("headers: a repeated Transfer-Encoding keeps the last value (current behavior)")
{
    // NOTE: like other ordinary headers the last one wins, so "gzip" then "chunked" is
    // accepted as chunked. Stricter servers reject a repeated Transfer-Encoding with 400,
    // because a proxy in front might read the first one (request smuggling).
    Parsed p = parse(crlf("POST / HTTP/1.1\nHost: x\nTransfer-Encoding: gzip\nTransfer-Encoding: chunked\n\n0\n\n"));
    CHECK(p.stage == ParseStage::done);

    CHECK_FAILS(crlf("POST / HTTP/1.1\nHost: x\nTransfer-Encoding: chunked\nTransfer-Encoding: gzip\n\n"), 501);
}

TEST_CASE("headers: a header value right up to the 431 limit is kept whole")
{
    std::string request = headerSectionOfSize(8192);
    Parsed p = parse(request);
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.headers["x"].size() == 8192 - std::string("GET / HTTP/1.1\r\nHost: x\r\nX: ").size());
}

// Regression test: a header section of 8190-8192 bytes used to get 431 when the final
// "\r\n\r\n" arrived split across recv() calls (its first bytes were counted as headers).
TEST_CASE("headers: the 431 boundary is the same byte by byte")
{
    CHECK(parse(headerSectionOfSize(8192), 1).stage == ParseStage::done);

    Parsed p = parse(headerSectionOfSize(8193), 1);
    CHECK(p.stage == ParseStage::failed);
    CHECK(p.request.code == 431);
}

TEST_CASE("headers: a header that only looks like the empty line does not end the headers")
{
    // "\r\n \r\n" (a space between) is a folded line, not the end of the headers
    CHECK_FAILS("GET / HTTP/1.1\r\nHost: x\r\n \r\n\r\n", 400);
}

// ---------------------------------------------------------------------------
// more edge cases: bodies
// ---------------------------------------------------------------------------

TEST_CASE("body: the headers arrive first, the body in a later recv()")
{
    std::string headers = crlf("POST / HTTP/1.1\nHost: x\nContent-Length: 5\n\n");
    Parsed p = parseSplit(headers + "hello", headers.size());
    CHECK(p.paused);
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == "hello");
}

TEST_CASE("body: a second request after the first one parses with a fresh parser")
{
    std::string first = crlf("POST /one HTTP/1.1\nHost: x\nContent-Length: 3\n\n") + "abc";
    std::string second = crlf("POST /two HTTP/1.1\nHost: x\nTransfer-Encoding: chunked\n\n2\nde\n0\n\n");

    Parsed one = parse(first + second);
    CHECK(one.stage == ParseStage::done);
    CHECK(one.request.gpath == "/one");
    CHECK(one.request.body == "abc");

    Parsed two = parse((first + second).substr(one.parser.offset));
    CHECK(two.stage == ParseStage::done);
    CHECK(two.request.gpath == "/two");
    CHECK(two.request.body == "de");
}

TEST_CASE("body: a body containing a valid chunked body is not decoded with Content-Length")
{
    std::string body = crlf("5\nhello\n0\n\n");
    Parsed p = parse(crlf("POST / HTTP/1.1\nHost: x\nContent-Length: ") + std::to_string(body.size())
                     + "\r\n\r\n" + body);
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == body);
}

TEST_CASE("limit: chunked body exactly at the limit over several chunks is fine")
{
    Parsed p = parse(CHUNKED + crlf("4\naaaa\n4\nbbbb\n2\ncc\n0\n\n"), 0, 10);
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == "aaaabbbbcc");

    p = parse(CHUNKED + crlf("4\naaaa\n4\nbbbb\n3\nccc\n0\n\n"), 0, 10);
    CHECK(p.request.code == 413);
}

TEST_CASE("limit: the largest size_t chunk size parses, then hits the limit (413)")
{
    CHECK_FAILS(CHUNKED + "ffffffffffffffff\r\n", 413);
    CHECK_FAILS(CHUNKED + "FFFFFFFFFFFFFFFF\r\n", 413);
}

TEST_CASE("limit: a huge limit with a body that has not arrived just waits")
{
    Parsed p = parse(crlf("POST / HTTP/1.1\nHost: x\nContent-Length: 5000000000\n\n"), 0,
                     std::numeric_limits<size_t>::max());
    CHECK(p.stage == ParseStage::request_body);
    CHECK(p.request.code == 200);
}

TEST_CASE("chunked: the CRLF after a chunk split across two recv() calls")
{
    std::string request = CHUNKED + crlf("5\nhello\n0\n\n");
    size_t cr = request.find("hello") + 5;           // the '\r' after the data
    Parsed p = parseSplit(request, cr + 1);          // "\r" in the first piece, "\n" in the second
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == "hello");
}

TEST_CASE("chunked: a zero-size chunk with an extension, then trailers")
{
    Parsed p = parse(CHUNKED + crlf("3\nabc\n0;final=yes\nX-A: 1\n\n"));
    CHECK(p.stage == ParseStage::done);
    CHECK(p.request.body == "abc");
}

TEST_CASE("chunked: trailer lines are not validated, only skipped (current behavior)")
{
    Parsed p = parse(CHUNKED + crlf("0\nnot a header line at all\n\n"));
    CHECK(p.stage == ParseStage::done);
}

// ---------------------------------------------------------------------------
// randomized tests (fixed seed: the same inputs every run, so failures repeat)
// ---------------------------------------------------------------------------

// The input split into random-sized pieces (1..maxPiece bytes), like an unpredictable network.
static Parsed parseRandomPieces(const std::string &input, std::mt19937 &random, size_t maxPiece)
{
    Parsed      result;
    std::string buffer;
    size_t      i = 0;

    while (i < input.size())
    {
        size_t piece = std::uniform_int_distribution<size_t>(1, maxPiece)(random);
        buffer.append(input, i, piece);
        i += piece;
        result.stage = parseRequest(buffer, result.request, result.parser);
        if (result.stage == ParseStage::headers_done)
        {
            result.parser.maxBodySize = MIB;
            startBody(result.request, result.parser);
            result.stage = parseRequest(buffer, result.request, result.parser);
        }
        if (result.stage == ParseStage::done || result.stage == ParseStage::failed)
            break;
    }
    return result;
}

static bool isKnownStatus(int code)
{
    return code == 200 || code == 400 || code == 413 || code == 431 || code == 501 || code == 505;
}

TEST_CASE("random: valid requests in random-sized pieces always give the same result")
{
    std::mt19937 random(42);
    for (const std::string &request : validRequests())
    {
        INFO("request: ", show(request));
        Parsed whole = parse(request);
        for (int round = 0; round < 200; round++)
        {
            CAPTURE(round);
            Parsed pieces = parseRandomPieces(request, random, 16);
            REQUIRE(pieces.stage == ParseStage::done);
            CHECK(pieces.request.headers == whole.request.headers);
            CHECK(pieces.request.body == whole.request.body);
            CHECK(pieces.request.gpath == whole.request.gpath);
            CHECK(pieces.request.query == whole.request.query);
        }
    }
}

// Changes one random byte, inserts one or deletes one.
static std::string mutate(std::string text, std::mt19937 &random)
{
    static const char interesting[] = "\r\n :;?%/0aZ\t\x01\x7f\xff";
    size_t at = std::uniform_int_distribution<size_t>(0, text.size() - 1)(random);
    char c = interesting[std::uniform_int_distribution<size_t>(0, sizeof(interesting) - 2)(random)];

    switch (random() % 3)
    {
        case 0:  text[at] = c; break;
        case 1:  text.insert(text.begin() + at, c); break;
        default: text.erase(at, 1); break;
    }
    return text;
}

TEST_CASE("random: mutated requests never crash and give the same answer whole or byte by byte")
{
    std::mt19937 random(1234);
    std::vector<std::string> requests = validRequests();
    int failedCount = 0;
    int doneCount = 0;

    for (int round = 0; round < 5000; round++)
    {
        std::string input = requests[round % requests.size()];
        int changes = 1 + random() % 3;
        for (int c = 0; c < changes; c++)
            input = mutate(input, random);

        INFO("input: ", show(input));
        Parsed whole = parse(input);
        Parsed bytes = parse(input, 1);

        // stays consistent with itself
        CHECK(isKnownStatus(whole.request.code));
        CHECK(whole.parser.offset <= input.size());
        CHECK(whole.stage == bytes.stage);
        CHECK(whole.request.code == bytes.request.code);
        if (whole.stage == ParseStage::failed)
            CHECK(whole.request.code != 200);
        else
            CHECK(whole.request.code == 200);
        if (whole.stage == ParseStage::done)
        {
            CHECK(whole.request.body == bytes.request.body);
            CHECK(whole.request.headers == bytes.request.headers);
            doneCount++;
        }
        if (whole.stage == ParseStage::failed)
            failedCount++;
    }
    // the mutations must actually exercise both outcomes
    CHECK(failedCount > 1000);
    CHECK(doneCount > 100);
}

TEST_CASE("random: random bytes never crash the parser")
{
    std::mt19937 random(99);
    for (int round = 0; round < 2000; round++)
    {
        size_t length = random() % 300;
        std::string input;
        for (size_t i = 0; i < length; i++)
            input += static_cast<char>(random() % 256);

        Parsed p = parse(input, 1 + random() % 10);
        CHECK(isKnownStatus(p.request.code));
        CHECK(p.parser.offset <= input.size());
    }
}

TEST_CASE("random: random chunked bodies decode back to the original data")
{
    std::mt19937 random(7);
    for (int round = 0; round < 300; round++)
    {
        std::string body;
        std::string request = CHUNKED;
        int chunks = random() % 10;
        for (int c = 0; c < chunks; c++)
        {
            std::string chunk;
            size_t size = 1 + random() % 300;
            for (size_t i = 0; i < size; i++)
                chunk += static_cast<char>(random() % 256);     // any byte, CR and LF included

            std::ostringstream hex;
            if (random() % 2)
                hex << std::uppercase;
            hex << std::hex << size;
            request += hex.str();
            if (random() % 4 == 0)
                request += ";ext=" + std::to_string(c);
            request += "\r\n" + chunk + "\r\n";
            body += chunk;
        }
        request += "0\r\n\r\n";

        CAPTURE(round);
        Parsed p = parseRandomPieces(request, random, 64);
        REQUIRE(p.stage == ParseStage::done);
        CHECK(p.request.body == body);
        CHECK(p.parser.offset == request.size());
    }
}
