/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   delete_handler.cpp                                 :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: hkonstan <hkonstan@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/17 13:57:02 by hkonstan          #+#    #+#             */
/*   Updated: 2026/12/17 16:00:12 by hkonstan         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "delete_handler.hpp"
#include "file_utils.hpp"
#include "main.hpp"             // buildErrorResponse
#include <cstdio>

static std::string pathOnDisk(const Location &location, const std::string &urlPath)
{
    std::string rest = urlPath.substr(location.path.size());

    if (rest.empty() || rest[0] != '/')
        rest = "/" + rest;
    return location.root + rest;
}

std::string handleDelete(const Location *location, const Request &request, const ErrorPages &pages)
{
    if (location == nullptr || location->root.empty())
        return buildErrorResponse(404, pages);

    std::string path = pathOnDisk(*location, request.gpath);

    if (!isRegularFile(path) && !isDirectory(path))
        return buildErrorResponse(404, pages);
    if (isDirectory(path))
        return buildErrorResponse(403, pages);

    if (std::remove(path.c_str()) != 0)
        return buildErrorResponse(403, pages);

    // 204 No Content: success, and by definition the response has no body
    return "HTTP/1.1 204 No Content\r\n"
           "Connection: close\r\n"
           "\r\n";
}
