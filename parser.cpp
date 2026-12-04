/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   parser.cpp                                         :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: hkonstan <hkonstan@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/01 15:39:45 by hariskon          #+#    #+#             */
/*   Updated: 2026/12/04 14:10:42 by hkonstan         ###   ########.fr       */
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

int checkMethod(std::string &method)
{
    const std::string valid_method[3] = {"GET", "POST", "DELETE"};
        const std::string invalid_method[6] = {"HEAD", "PATCH", "PUT", "OPTIONS", "CONNECT", "TRACE"};
        const std::string validChars = 
        "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
        "abcdefghijklmnopqrstuvwxyz"
        "0123456789"
        "!#$%&'*+-.^_`|~";
        
        if (valid_method->find(method))
        {
            return 1;
        }
        else if(method.find_first_of(validChars) == std::string::npos)
        {
            return 500;
        }
        else
        {
            return 400;
        }
}

static ParseResult checkLine(const std::string &buffer, Request &request, RequestParser &parser)
{
    (void)buffer;
    (void)request;
    (void)parser;
    
    size_t end = buffer.find("\r\n");
    if (end != std::string::npos)
    {
        request.method = buffer.substr(0, buffer.find(' '));
        checkMethod(request.method);
    }
    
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
