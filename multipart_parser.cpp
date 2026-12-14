/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   multipart_parser.cpp                               :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lpieck <lpieck@student.codam.nl>           +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/14 16:45:57 by lpieck            #+#    #+#             */
/*   Updated: 2026/12/14 16:45:57 by lpieck           ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "multipart_parser.hpp"

#include <cctype>

// Returns a lowercase copy: header names and values like "multipart/form-data" and
// "filename=" are case-insensitive, so they are searched for in lowercase.
static std::string toLower(std::string text)
{
    for (size_t i = 0; i < text.size(); i++)
        text[i] = static_cast<char>(tolower(static_cast<unsigned char>(text[i])));
    return text;
}

bool isMultipartForm(const std::string &contentType)
{
    // starts with "multipart/form-data" (usually followed by "; boundary=...")
    return toLower(contentType).find("multipart/form-data") == 0;
}

std::string findBoundary(const std::string &contentType)
{
    const std::string key = "boundary=";

    size_t start = toLower(contentType).find(key);
    if (start == std::string::npos)
        return "";
    start += key.size();

    // the boundary runs until the next ';' (another parameter) or the end of the value
    size_t end = contentType.find(';', start);
    std::string boundary = contentType.substr(start, end - start);

    // it may be quoted: boundary="XyZ"
    if (boundary.size() >= 2 && boundary.front() == '"' && boundary.back() == '"')
        boundary = boundary.substr(1, boundary.size() - 2);
    return boundary;
}

// Finds filename="..." in the header section of one part, e.g. in
//   Content-Disposition: form-data; name="file"; filename="cat.png"
// Returns "" when the part has no file name.
static std::string fileNameFromPartHeaders(const std::string &partHeaders)
{
    const std::string key = "filename=\"";

    size_t start = toLower(partHeaders).find(key);
    if (start == std::string::npos)
        return "";
    start += key.size();

    size_t end = partHeaders.find('"', start);
    if (end == std::string::npos)
        return "";
    return partHeaders.substr(start, end - start);
}

bool parseMultipart(const std::string &body, const std::string &boundary,
    std::vector<UploadedFile> &files)
{
    const std::string delimiter = "--" + boundary;

    // `position` always points just after a delimiter we have found
    size_t position = body.find(delimiter);
    if (position == std::string::npos)
        return false;
    position += delimiter.size();

    while (true)
    {
        // "--" right after a delimiter marks the end of the body
        if (body.compare(position, 2, "--") == 0)
            return true;

        // otherwise a new part starts: the delimiter line must end with "\r\n"
        if (body.compare(position, 2, "\r\n") != 0)
            return false;
        position += 2;

        // the part's headers end at the first empty line
        size_t headersEnd = body.find("\r\n\r\n", position);
        if (headersEnd == std::string::npos)
            return false;
        std::string partHeaders = body.substr(position, headersEnd - position);
        size_t contentStart = headersEnd + 4;

        // the content ends at the "\r\n" in front of the next delimiter
        size_t contentEnd = body.find("\r\n" + delimiter, contentStart);
        if (contentEnd == std::string::npos)
            return false;

        std::string fileName = fileNameFromPartHeaders(partHeaders);
        if (!fileName.empty())
        {
            UploadedFile file;
            file.fileName = fileName;
            file.content = body.substr(contentStart, contentEnd - contentStart);
            files.push_back(file);
        }

        // jump over "\r\n" + delimiter, to just after the next delimiter
        position = contentEnd + 2 + delimiter.size();
    }
}
