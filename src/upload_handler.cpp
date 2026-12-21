/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   upload_handler.cpp                                 :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lpieck <lpieck@student.codam.nl>           +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/14 16:45:57 by lpieck            #+#    #+#             */
/*   Updated: 2026/12/14 16:45:57 by lpieck           ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "upload_handler.hpp"
#include "multipart_parser.hpp"
#include "upload_storage.hpp"
#include "file_utils.hpp"     // isDirectory
#include "main.hpp"     // buildErrorResponse

#include <iostream>
#include <vector>

// Name used for a raw upload when the URL does not name the file.
static const std::string DEFAULT_FILE_NAME = "upload";
static const size_t MAX_FILES_PER_UPLOAD = 20;

// Returns the value of a request header (names are stored lowercase), or "".
static std::string headerValue(const Request &request, const std::string &name)
{
    auto header = request.headers.find(name);

    if (header == request.headers.end())
        return "";
    return header->second;
}

// File name for a raw upload: the last part of the URL after the location's path.
//   location "/uploads", path "/uploads/cat.png"  -> "cat.png"
//   location "/uploads", path "/uploads/" or "/uploads"  -> ""
static std::string fileNameFromUrl(const Location &location, const std::string &path)
{
    std::string rest = path.substr(location.path.size());

    return rest.substr(rest.find_last_of('/') + 1);
}

// Works out which file(s) the request body holds and adds them to `files`.
// Returns false if the body is a broken or empty multipart form.
static bool collectFiles(const Location &location, const Request &request,
    std::vector<UploadedFile> &files)
{
    std::string contentType = headerValue(request, "content-type");

    if (isMultipartForm(contentType))
    {
        std::string boundary = findBoundary(contentType);
        if (boundary.empty())
            return false;
        if (!parseMultipart(request.body, boundary, files))
            return false;
        return !files.empty();          // a form without any file: nothing to store
    }

    // any other content type: the body itself is the file
    UploadedFile file;
    file.fileName = fileNameFromUrl(location, request.gpath);
    if (file.fileName.empty())
        file.fileName = DEFAULT_FILE_NAME;
    file.content = request.body;
    files.push_back(file);
    return true;
}

// 201 Created, with a short plain text body listing where each file was stored:
//   Stored uploads/cat.png
static std::string buildCreatedResponse(const Location &location,
    const std::vector<std::string> &savedNames)
{
    std::string body;
    for (const std::string &name : savedNames)
        body += "Stored " + location.uploadStore + "/" + name + "\n";

    return "HTTP/1.1 201 Created\r\n"
           "Content-Type: text/plain\r\n"
           "Content-Length: " + std::to_string(body.size()) + "\r\n"
           "Connection: close\r\n"
           "\r\n"
           + body;
}

std::string handleUpload(const Location &location, const Request &request, const ErrorPages &pages)
{
    if (!isDirectory(location.uploadStore))
    {
        std::cerr << "upload_store is not a directory: " << location.uploadStore << "\n";
        return buildErrorResponse(500, pages);
    }

    std::vector<UploadedFile> files;
    if (!collectFiles(location, request, files))
        return buildErrorResponse(400, pages);
    if (files.size() > MAX_FILES_PER_UPLOAD)
        return buildErrorResponse(413, pages);

    // Check every name before storing anything, so a bad name in the middle of a
    // form does not leave half of the form stored.
    for (UploadedFile &file : files)
    {
        file.fileName = safeFileName(file.fileName);
        if (file.fileName.empty())
            return buildErrorResponse(400, pages);
    }

    std::vector<std::string> savedNames;
    for (const UploadedFile &file : files)
    {
        std::string savedName;
        if (!saveNewFile(location.uploadStore, file.fileName, file.content, savedName))
        {
            std::cerr << "could not store upload " << file.fileName << " in "
                      << location.uploadStore << "\n";
            return buildErrorResponse(500, pages);
        }
        savedNames.push_back(savedName);
    }
    return buildCreatedResponse(location, savedNames);
}
