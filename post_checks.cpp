/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   post_checks.cpp                                    :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lpieck <lpieck@student.codam.nl>           +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/14 16:45:57 by lpieck            #+#    #+#             */
/*   Updated: 2026/12/14 16:45:57 by lpieck           ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "post_checks.hpp"
#include "main.hpp"     // buildErrorResponse

#include <algorithm>

// True if "POST" is in the location's `methods` list.
static bool allowsPost(const Location &location)
{
    const std::vector<std::string> &methods = location.methods;

    return std::find(methods.begin(), methods.end(), "POST") != methods.end();
}

int checkPost(const Request &request, const Location *location)
{
    // the path is not inside any location block: there is nowhere to store the upload
    if (location == nullptr)
        return 403;

    if (!allowsPost(*location))
        return 405;

    // POST is allowed here, but uploads are switched off (CGI will use POST later)
    if (location->uploadStore.empty())
        return 403;

    // The parser has already refused every Transfer-Encoding except "chunked", so if
    // the header is present, the body is chunked.
    bool hasContentLength = request.headers.count("content-length") > 0;
    bool isChunked = request.headers.count("transfer-encoding") > 0;
    if (!hasContentLength && !isChunked)
        return 411;

    return 200;
}

std::string buildMethodNotAllowedResponse(const Location &location)
{
    // "GET, DELETE"
    std::string allowedMethods;
    for (size_t i = 0; i < location.methods.size(); i++)
    {
        if (i > 0)
            allowedMethods += ", ";
        allowedMethods += location.methods[i];
    }

    // Start from the normal 405 error response and add the Allow header right after
    // its first line (the status line "HTTP/1.1 405 Method Not Allowed\r\n").
    std::string response = buildErrorResponse(405);
    size_t endOfStatusLine = response.find("\r\n") + 2;
    response.insert(endOfStatusLine, "Allow: " + allowedMethods + "\r\n");
    return response;
}
