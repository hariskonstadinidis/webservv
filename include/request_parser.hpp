/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   request_parser.hpp                                 :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: hariskon <hariskonstadinidis@gmail.com>    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/01 16:30:43 by hariskon          #+#    #+#             */
/*   Updated: 2026/12/01 16:58:07 by hariskon         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#pragma once

#include <string>
#include <unordered_map>
#include <cstddef>

// Stages in the order a request goes through them.
enum class ParseStage
{
    request_line,       // "METHOD TARGET VERSION"
    request_header,     // "Name: value" lines up to the empty line
    headers_done,       // pause: the caller routes the request, sets maxBodySize, calls startBody
    request_body,       // exactly contentLength bytes
    chunk_size,         // chunked body: the "<hex size>" line before each chunk
    chunk_data,         // chunked body: the chunk bytes and the "\r\n" after them
    chunk_trailer,      // chunked body: optional trailer lines up to the final empty line
    done,
    failed
};

struct Request
{
    std::string method;
    std::string gpath;          // decoded path without the query, "//" merged ("/my file.html")
    std::string query;          // after the first '?', kept encoded as sent ("q=a%26b"), for CGI
    std::string version;
    std::unordered_map<std::string, std::string> headers;
    std::string body;
    int         code = 200;     // status decided so far; anything but 200 means answer with an error
};

struct RequestParser
{
    ParseStage stage = ParseStage::request_line;
    size_t     offset = 0;
    size_t     contentLength = 0;   // body size from Content-Length (0 = no body)
    bool       chunked = false;     // body uses Transfer-Encoding: chunked
    size_t     chunkSize = 0;       // size of the chunk being read (chunk_data)
    size_t     trailerSize = 0;     // bytes of chunked trailer lines seen so far
    size_t     maxBodySize = 1024 * 1024;  // body limit (413 above it); set by the caller
                                           // at headers_done, from the matched location
};

// Parses as much of the request as the buffer allows and returns the stage it ended in:
// done = whole request parsed, failed = bad request (status in request.code),
// anything else = still waiting for more bytes.
ParseStage parseRequest(const std::string &buffer, Request &request, RequestParser &parser);

// Resumes the parser after headers_done, once the caller has set parser.maxBodySize:
// refuses a Content-Length over the limit (413), otherwise moves on to reading the body
// (or straight to done when there is none). Call parseRequest again afterwards, since
// body bytes may already be in the buffer.
void startBody(Request &request, RequestParser &parser);

// Drops the bytes of the body that are already parsed, so a big upload is not kept twice.
void discardParsed(std::string &buffer, RequestParser &parser);
