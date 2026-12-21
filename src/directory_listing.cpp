/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   directory_listing.cpp                              :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lpieck <lpieck@student.codam.nl>           +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/15 11:55:40 by lpieck            #+#    #+#             */
/*   Updated: 2026/12/15 11:55:40 by lpieck           ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "directory_listing.hpp"
#include "file_utils.hpp"
#include "url_encoding.hpp"

#include <algorithm>
#include <dirent.h>
#include <vector>

// Reads the names in a directory, without "." and "..", sorted alphabetically.
// Returns false if the directory can't be opened.
static bool readEntryNames(const std::string &directoryPath, std::vector<std::string> &names)
{
    DIR *directory = opendir(directoryPath.c_str());
    if (directory == nullptr)
        return false;

    // readdir() returns the next entry each time, and nullptr after the last one
    struct dirent *entry;
    while ((entry = readdir(directory)) != nullptr)
    {
        std::string name = entry->d_name;
        if (name != "." && name != "..")
            names.push_back(name);
    }
    closedir(directory);

    std::sort(names.begin(), names.end());
    return true;
}

// One line of the list: <li><a href="cat.png">cat.png</a></li>
// The link is percent-encoded (it is a URL), the visible text is HTML-escaped.
static std::string listItem(const std::string &name)
{
    return "<li><a href=\"" + percentEncode(name) + "\">" + htmlEscape(name) + "</a></li>\n";
}

bool buildDirectoryListing(const std::string &directoryPath, const std::string &urlPath,
    std::string &html)
{
    std::vector<std::string> names;
    if (!readEntryNames(directoryPath, names))
        return false;

    std::string title = "Index of " + htmlEscape(urlPath);
    html = "<html><head><title>" + title + "</title></head><body>\n"
           "<h1>" + title + "</h1>\n"
           "<ul>\n";

    // a link one level up, except at the top of the site
    if (urlPath != "/")
        html += listItem("../");

    for (const std::string &name : names)
    {
        if (isDirectory(directoryPath + "/" + name))
            html += listItem(name + "/");
        else
            html += listItem(name);
    }

    html += "</ul>\n</body></html>\n";
    return true;
}
