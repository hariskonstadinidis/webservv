/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   file_utils.cpp                                     :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lpieck <lpieck@student.codam.nl>           +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/15 11:55:40 by lpieck            #+#    #+#             */
/*   Updated: 2026/12/15 11:55:40 by lpieck           ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "file_utils.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

bool isDirectory(const std::string &path)
{
    struct stat info;

    if (stat(path.c_str(), &info) == -1)
        return false;
    return S_ISDIR(info.st_mode);
}

bool isRegularFile(const std::string &path)
{
    struct stat info;

    if (stat(path.c_str(), &info) == -1)
        return false;
    return S_ISREG(info.st_mode);
}

bool readWholeFile(const std::string &path, std::string &content)
{
    int fd = open(path.c_str(), O_RDONLY);
    if (fd == -1)
        return false;

    // read() returns at most sizeof(buffer) bytes at a time, 0 at the end of the file
    char buffer[4096];
    content.clear();
    while (true)
    {
        ssize_t bytesRead = read(fd, buffer, sizeof(buffer));
        if (bytesRead == 0)
            break;
        if (bytesRead < 0)
        {
            close(fd);
            return false;
        }
        content.append(buffer, bytesRead);
    }
    close(fd);
    return true;
}

std::string pathOnDisk(const Location &location, const std::string &urlPath)
{
    std::string rest = urlPath.substr(location.path.size());

    if (rest.empty() || rest[0] != '/')
        rest = "/" + rest;
    return location.root + rest;
}
