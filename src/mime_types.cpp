/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   mime_types.cpp                                     :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lpieck <lpieck@student.codam.nl>           +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/15 11:55:40 by lpieck            #+#    #+#             */
/*   Updated: 2026/12/15 11:55:40 by lpieck           ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "mime_types.hpp"

#include <cctype>
#include <map>

// The extension in lowercase, without the dot: "photos/Cat.PNG" -> "png".
// Returns "" when the file name has no extension.
static std::string extensionOf(const std::string &path)
{
    size_t slash = path.rfind('/');
    size_t dot = path.rfind('.');

    // no dot, or the last dot is in a folder name ("my.dir/file")
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash))
        return "";

    std::string extension = path.substr(dot + 1);
    for (size_t i = 0; i < extension.size(); i++)
        extension[i] = static_cast<char>(tolower(static_cast<unsigned char>(extension[i])));
    return extension;
}

std::string contentTypeFor(const std::string &path)
{
    static const std::map<std::string, std::string> types = {
        {"html", "text/html"},
        {"htm",  "text/html"},
        {"css",  "text/css"},
        {"js",   "text/javascript"},
        {"json", "application/json"},
        {"txt",  "text/plain"},
        {"png",  "image/png"},
        {"jpg",  "image/jpeg"},
        {"jpeg", "image/jpeg"},
        {"gif",  "image/gif"},
        {"svg",  "image/svg+xml"},
        {"ico",  "image/x-icon"},
        {"pdf",  "application/pdf"},
        {"mp4",  "video/mp4"},
    };

    auto found = types.find(extensionOf(path));
    if (found == types.end())
        return "application/octet-stream";
    return found->second;
}
