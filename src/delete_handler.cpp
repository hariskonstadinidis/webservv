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

std::string handleDelete(const Location *location, const Request &request, const ErrorPages &pages)
{
    if (location == nullptr || location->root.empty())
        return buildErrorResponse(404, pages);

    std::string path = pathOnDisk(*location, request.gpath);

    if (isDirectory(path))
        return buildErrorResponse(403, pages);      // only files can be deleted
    if (!isRegularFile(path))
        return buildErrorResponse(404, pages);

    if (std::remove(path.c_str()) != 0)
        return buildErrorResponse(403, pages);

    // 204: done, and a 204 has no body
    return "HTTP/1.1 204 No Content\r\n"
           "Connection: close\r\n"
           "\r\n";
}
