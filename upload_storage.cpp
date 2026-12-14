/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   upload_storage.cpp                                 :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lpieck <lpieck@student.codam.nl>           +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/14 16:45:57 by lpieck            #+#    #+#             */
/*   Updated: 2026/12/14 16:45:57 by lpieck           ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "upload_storage.hpp"

#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

// How many numbered names ("cat_1.png", "cat_2.png", ...) to try before giving up.
static const int MAX_NAME_ATTEMPTS = 1000;

std::string safeFileName(const std::string &name)
{
    // keep only the part after the last '/' or '\' (npos + 1 == 0: keep everything)
    std::string base = name.substr(name.find_last_of("/\\") + 1);

    if (base.empty() || base == "." || base == "..")
        return "";
    return base;
}

bool isDirectory(const std::string &path)
{
    struct stat info;

    if (stat(path.c_str(), &info) == -1)
        return false;
    return S_ISDIR(info.st_mode);
}

// Adds a number in front of the extension:
//   ("cat.png", 2) -> "cat_2.png"    ("notes", 2) -> "notes_2"
// A name that only starts with a dot has no extension: (".bashrc", 2) -> ".bashrc_2"
static std::string numberedName(const std::string &name, int number)
{
    size_t dot = name.rfind('.');

    if (dot == std::string::npos || dot == 0)
        return name + "_" + std::to_string(number);
    return name.substr(0, dot) + "_" + std::to_string(number) + name.substr(dot);
}

// write() may write less than asked, so keep writing until everything is out.
static bool writeAll(int fd, const std::string &content)
{
    size_t written = 0;

    while (written < content.size())
    {
        ssize_t result = write(fd, content.data() + written, content.size() - written);
        if (result <= 0)
            return false;
        written += result;
    }
    return true;
}

bool saveNewFile(const std::string &directory, const std::string &wantedName,
    const std::string &content, std::string &savedName)
{
    for (int attempt = 0; attempt < MAX_NAME_ATTEMPTS; attempt++)
    {
        std::string name = wantedName;
        if (attempt > 0)
            name = numberedName(wantedName, attempt);
        std::string path = directory + "/" + name;

        // O_EXCL: if the file already exists, open() fails with EEXIST instead of
        // opening it, so one upload can never overwrite another
        int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0644);
        if (fd == -1)
        {
            if (errno == EEXIST)
                continue;       // name taken: try the next number
            return false;       // any other reason (no permission, disk full, ...)
        }

        bool written = writeAll(fd, content);
        close(fd);
        if (!written)
            return false;

        savedName = name;
        return true;
    }
    return false;
}
