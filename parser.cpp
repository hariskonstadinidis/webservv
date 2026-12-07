/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   parser.cpp                                         :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: hariskon <hariskonstadinidis@gmail.com>    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/01 15:39:45 by hariskon          #+#    #+#             */
/*   Updated: 2026/12/07 16:43:56 by hariskon         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "parser.hpp"

#include <cctype>

// Maximum size of the request line + headers (everything before "\r\n\r\n").
static const size_t MAX_HEADER_SIZE = 8192;

static int checkMethod(const std::string &method)
{
    const std::string validChars =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
        "abcdefghijklmnopqrstuvwxyz"
        "0123456789"
        "!#$%&'*+-.^_`|~";

    if (method.empty() || method.find_first_not_of(validChars) != std::string::npos)
        return 400;
    if (method == "GET" || method == "POST" || method == "DELETE")
        return 200;
    return 501;
}

static void fail(Request &request, RequestParser &parser, int code)
{
    request.code = code;
    parser.stage = ParseStage::failed;
}

static bool headerSectionTooLarge(const std::string &buffer)
{
    size_t headerEnd = buffer.find("\r\n\r\n");
    size_t length = (headerEnd == std::string::npos) ? buffer.size() : headerEnd;
    return length > MAX_HEADER_SIZE;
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
// (not "HTTP/<digit>.<digit>"), 505 = well-formed but not a version we speak.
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

static bool checkLine(const std::string &buffer, Request &request, RequestParser &parser)
{
    size_t end = buffer.find("\r\n", parser.offset);

    if (end == std::string::npos)   // line not finished yet (sizes are checked in parseRequest)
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

    request.method = method;
    request.gpath = target;
    request.version = version;
    parser.offset = end + 2;
    parser.stage = ParseStage::request_header;
    return true;
}

static bool checkHeaderLine(const std::string &buffer, Request &request, RequestParser &parser)
{
    (void)request;

    // offset - 2 so the "\r\n" that ended the request line counts as the start of the blank line
    if (buffer.find("\r\n\r\n", parser.offset - 2) == std::string::npos)
        return false;

    parser.stage = ParseStage::done;
    return true;
}

static bool checkBody(const std::string &buffer, Request &request, RequestParser &parser)
{
    (void)buffer;
    (void)request;
    (void)parser;
    return false;
}

ParseResult parseRequest(const std::string &buffer, Request &request, RequestParser &parser)
{
    if (headerSectionTooLarge(buffer))
    {
        fail(request, parser, 431);
        return ParseResult::too_large;
    }
    // run the stages until the request is finished or we are out of bytes
    while (parser.stage != ParseStage::done && parser.stage != ParseStage::failed)
    {
        bool progressed = false;

        if (parser.stage == ParseStage::request_line)
            progressed = checkLine(buffer, request, parser);
        else if (parser.stage == ParseStage::request_header)
            progressed = checkHeaderLine(buffer, request, parser);
        else if (parser.stage == ParseStage::request_body)
            progressed = checkBody(buffer, request, parser);

        if (!progressed)
            return ParseResult::incomplete;
    }

    if (parser.stage == ParseStage::done)
        return ParseResult::complete;
    if (request.code == 431)
        return ParseResult::too_large;
    return ParseResult::bad_request;
}
