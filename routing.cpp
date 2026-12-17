/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   routing.cpp                                        :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: hariskon <hariskonstadinidis@gmail.com>    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/14 15:37:11 by hariskon          #+#    #+#             */
/*   Updated: 2026/12/14 15:37:14 by hariskon         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "routing.hpp"

#include <algorithm>
#include <cctype>

static std::string lower(std::string text)
{
    for (size_t i = 0; i < text.size(); i++)
        text[i] = static_cast<char>(tolower(static_cast<unsigned char>(text[i])));
    return text;
}

static std::string hostName(const std::string &hostHeader)
{
    size_t end;

    if (!hostHeader.empty() && hostHeader[0] == '[')
    {
        end = hostHeader.find(']');
        if (end == std::string::npos)
            return lower(hostHeader);
        return lower(hostHeader.substr(0, end + 1));
    }
    end = hostHeader.find(':');
    return lower(hostHeader.substr(0, end));    // npos: the whole string
}

const ServerConfig *findServer(const Listener &listener, const std::string &hostHeader)
{
    std::string host = hostName(hostHeader);

    for (const ServerConfig *server : listener.servers)
        for (const std::string &name : server->serverNames)
            if (lower(name) == host)
                return server;
    return listener.servers[0];
}

// True if `method` is in the location's `methods` list (the default is just GET).
bool allowsMethod(const Location &location, const std::string &method)
{
    const std::vector<std::string> &methods = location.methods;

    return std::find(methods.begin(), methods.end(), method) != methods.end();
}

// Locations are sorted longest path first, so the first match is the most specific.
const Location *findLocation(const ServerConfig &server, const std::string &path)
{
    for (const Location &location : server.locations)
    {
        const std::string &prefix = location.path;

        if (path.compare(0, prefix.size(), prefix) != 0)
            continue;
        if (path.size() == prefix.size() || prefix.back() == '/' || path[prefix.size()] == '/')
            return &location;
    }
    return nullptr;
}
