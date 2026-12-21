/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   multipart_parser.hpp                               :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lpieck <lpieck@student.codam.nl>           +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/14 16:45:57 by lpieck            #+#    #+#             */
/*   Updated: 2026/12/14 16:45:57 by lpieck           ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#pragma once

#include <string>
#include <vector>

struct UploadedFile
{
    std::string fileName;   // as sent by the client: not safe to use as a path yet
    std::string content;
};

// A form with a file input (or `curl -F`) sends "multipart/form-data". The
// Content-Type names the boundary, and the body is parts separated by it:
//
//   Content-Type: multipart/form-data; boundary=XyZ
//
//   --XyZ
//   Content-Disposition: form-data; name="file"; filename="cat.png"
//
//   <bytes of cat.png>
//   --XyZ--
//
// Each part has its own headers, an empty line, then its content. "--XyZ--" ends the body.

// True if the Content-Type value is "multipart/form-data" (with any parameters).
bool isMultipartForm(const std::string &contentType);

// The boundary from the Content-Type value, or "" if it has none.
std::string findBoundary(const std::string &contentType);

// Adds the file parts of the body to `files`. Parts without a file name (text
// fields, an empty file input) are skipped. False if the body is malformed.
bool parseMultipart(const std::string &body, const std::string &boundary,
    std::vector<UploadedFile> &files);
