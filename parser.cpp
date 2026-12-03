/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   parser.cpp                                         :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: hariskon <hariskonstadinidis@gmail.com>    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/01 15:39:45 by hariskon          #+#    #+#             */
/*   Updated: 2026/12/03 11:28:48 by hariskon         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "parser.hpp"

// Maximum size of the request line + headers (everything before "\r\n\r\n").
static const size_t MAX_HEADER_SIZE = 8192;

static ParseResult checkHeaders(const std::string &buffer)
{
    size_t headerEnd = buffer.find("\r\n\r\n");

    if (headerEnd == std::string::npos)
    {
        if (buffer.size() > MAX_HEADER_SIZE)
            return ParseResult::too_large;
        return ParseResult::incomplete;
    }

    if (headerEnd > MAX_HEADER_SIZE)
        return ParseResult::too_large;
    return ParseResult::complete;
}

static ParseResult checkLine(const std::string &buffer, Request &request, RequestParser &parser)
{
    (void)buffer;
    (void)request;
    (void)parser;
    return ParseResult::incomplete;
}

static ParseResult checkHeaderLine(const std::string &buffer, Request &request, RequestParser &parser)
{
    (void)buffer;
    (void)request;
    (void)parser;
    return ParseResult::incomplete;
}

ParseResult parseRequest(const std::string &buffer, Request &request, RequestParser &parser)
{
    switch (parser.stage)
    {
        case ParseStage::request_line:
            checkLine(buffer, request, parser);
            break;
        case ParseStage::request_header:
            checkHeaderLine(buffer, request, parser);
            break;
        default:
            break;
    }
    // TODO: return the stage results above; until then keep the "\r\n\r\n" check
    return checkHeaders(buffer);
}
