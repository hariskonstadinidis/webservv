/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   get_handler.cpp                                    :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lpieck <lpieck@student.codam.nl>           +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/15 11:55:40 by lpieck            #+#    #+#             */
/*   Updated: 2026/12/15 11:55:40 by lpieck           ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "get_handler.hpp"
#include "directory_listing.hpp"
#include "file_utils.hpp"
#include "mime_types.hpp"
#include "post_checks.hpp"      // buildMethodNotAllowedResponse
#include "url_encoding.hpp"
#include "main.hpp"             // buildErrorResponse

#include <algorithm>

// ---------------------------------------------------------------------------
// responses
// ---------------------------------------------------------------------------

// 200 OK with a body of the given type.
static std::string buildOkResponse(const std::string &contentType, const std::string &body)
{
    return "HTTP/1.1 200 OK\r\n"
           "Content-Type: " + contentType + "\r\n"
           "Content-Length: " + std::to_string(body.size()) + "\r\n"
           "Connection: close\r\n"
           "\r\n"
           + body;
}

// 301 Moved Permanently: tells the browser to ask for `url` instead.
static std::string buildRedirectResponse(const std::string &url)
{
    std::string body = "<html><body><a href=\"" + htmlEscape(url) + "\">Moved here</a></body></html>\n";

    return "HTTP/1.1 301 Moved Permanently\r\n"
           "Location: " + url + "\r\n"
           "Content-Type: text/html\r\n"
           "Content-Length: " + std::to_string(body.size()) + "\r\n"
           "Connection: close\r\n"
           "\r\n"
           + body;
}

// ---------------------------------------------------------------------------
// helpers
// ---------------------------------------------------------------------------

static bool allowsGet(const Location &location)
{
    const std::vector<std::string> &methods = location.methods;

    return std::find(methods.begin(), methods.end(), "GET") != methods.end();
}

// Swaps the location's path in the URL for the location's root:
//   location "/uploads", root "uploads", URL "/uploads/cat.png" -> "uploads/cat.png"
//   location "/",        root ".",       URL "/index.html"      -> "./index.html"
// The parser has already refused URLs with ".." in them, so the result can't point
// outside of the root.
static std::string pathOnDisk(const Location &location, const std::string &urlPath)
{
    std::string rest = urlPath.substr(location.path.size());

    if (rest.empty() || rest[0] != '/')
        rest = "/" + rest;
    return location.root + rest;
}

// 200 with the contents of a file, or 403 if it exists but can't be read.
static std::string serveFile(const std::string &path)
{
    std::string content;

    if (!readWholeFile(path, content))
        return buildErrorResponse(403);
    return buildOkResponse(contentTypeFor(path), content);
}

// A URL that points at a directory: see the list in get_handler.hpp.
static std::string serveDirectory(const Location &location, const Request &request,
    const std::string &directoryPath)
{
    // "/uploads" -> "/uploads/". Without the '/', a link "cat.png" in the page would
    // be resolved by the browser as "/cat.png" instead of "/uploads/cat.png".
    if (request.gpath.back() != '/')
    {
        std::string url = percentEncode(request.gpath) + "/";
        if (!request.query.empty())
            url += "?" + request.query;
        return buildRedirectResponse(url);
    }

    if (!location.index.empty())
    {
        std::string indexPath = directoryPath + "/" + location.index;
        if (isRegularFile(indexPath))
            return serveFile(indexPath);
    }

    if (location.autoindex)
    {
        std::string html;
        if (!buildDirectoryListing(directoryPath, request.gpath, html))
            return buildErrorResponse(403);
        return buildOkResponse("text/html", html);
    }

    // no index file and no listing allowed: the directory exists, but can't be shown
    return buildErrorResponse(403);
}

// ---------------------------------------------------------------------------
// GET
// ---------------------------------------------------------------------------

std::string handleGet(const Location *location, const Request &request)
{
    if (location == nullptr)
        return buildErrorResponse(404);

    if (!allowsGet(*location))
        return buildMethodNotAllowedResponse(*location);

    // A location with `return` (a redirect) has no root. Redirects are part of the
    // routing that is still to do (see TODO.md); until then there is nothing to serve.
    if (location->root.empty())
        return buildErrorResponse(404);

    std::string path = pathOnDisk(*location, request.gpath);

    if (isDirectory(path))
        return serveDirectory(*location, request, path);
    if (isRegularFile(path))
        return serveFile(path);
    return buildErrorResponse(404);
}
