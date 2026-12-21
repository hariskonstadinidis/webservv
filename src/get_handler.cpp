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

// 200 with the contents of a file, or 403 if it exists but can't be read.
static std::string serveFile(const std::string &path, const ErrorPages &pages)
{
    std::string content;

    if (!readWholeFile(path, content))
        return buildErrorResponse(403, pages);
    return buildOkResponse(contentTypeFor(path), content);
}

// A URL that points at a directory (the cases are listed in get_handler.hpp).
static std::string serveDirectory(const Location &location, const Request &request,
    const std::string &directoryPath, const ErrorPages &pages)
{
    // "/uploads" -> "/uploads/". Without the '/', a link "cat.png" in the page would
    // be resolved by the browser as "/cat.png" instead of "/uploads/cat.png".
    if (request.gpath.back() != '/')
    {
        std::string url = percentEncode(request.gpath) + "/";
        if (!request.query.empty())
            url += "?" + request.query;
        return buildRedirectResponse(301, url);
    }

    if (!location.index.empty())
    {
        std::string indexPath = directoryPath + "/" + location.index;
        if (isRegularFile(indexPath))
            return serveFile(indexPath, pages);
    }

    if (location.autoindex)
    {
        std::string html;
        if (!buildDirectoryListing(directoryPath, request.gpath, html))
            return buildErrorResponse(403, pages);
        return buildOkResponse("text/html", html);
    }

    // no index file and no listing allowed: the directory exists, but can't be shown
    return buildErrorResponse(403, pages);
}

// The response for a GET, before the upload-location security headers are added.
static std::string serveGet(const Location *location, const Request &request, const ErrorPages &pages)
{
    if (location == nullptr)
        return buildErrorResponse(404, pages);

    // client.cpp has already answered 405 and redirects, so only a location without
    // root is left; the config parser rejects those unless they have a `return`.
    if (location->root.empty())
        return buildErrorResponse(404, pages);

    std::string path = pathOnDisk(*location, request.gpath);

    if (isDirectory(path))
        return serveDirectory(*location, request, path, pages);
    if (isRegularFile(path))
        return serveFile(path, pages);
    return buildErrorResponse(404, pages);
}

// Locations that hold uploads get headers that stop the browser from running uploaded files.
std::string handleGet(const Location *location, const Request &request, const ErrorPages &pages)
{
    std::string response = serveGet(location, request, pages);

    if (location && !location->uploadStore.empty())
        response.insert(response.find("\r\n") + 2,
            "Content-Security-Policy: sandbox\r\nX-Content-Type-Options: nosniff\r\n");
    return response;
}
