/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   parser.hpp                                         :+:      :+:    :+:   */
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

enum class ParseStage
{
    request_line,
    request_body,
    request_header,
    failed,
    done
};

struct Request
{
    std::string method;
    std::string gpath;
    std::string version;
    std::unordered_map<std::string, std::string> headers;
    std::string body;
    int         code = 200;     // status decided so far; anything but 200 means answer with an error
};

struct RequestParser
{
    ParseStage stage = ParseStage::request_line;
    size_t     offset = 0;
    size_t     contentLength = 0;
};

enum class ParseResult
{
    incomplete,
    complete,
    too_large,      // request line + headers exceed the size cap (431)
    bad_request     // malformed request (400)
};

ParseResult parseRequest(const std::string &buffer, Request &request, RequestParser &parser);
