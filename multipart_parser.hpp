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

// One file to store: its name and its bytes.
struct UploadedFile
{
    std::string fileName;   // as sent by the client: NOT safe to use as a path yet
    std::string content;
};

// A browser form with a file input (and `curl -F`) sends its body as
// "multipart/form-data". The header says which "boundary" separates the parts:
//
//   Content-Type: multipart/form-data; boundary=XyZ
//
// and the body looks like this (every line ends in \r\n):
//
//   --XyZ
//   Content-Disposition: form-data; name="comment"
//
//   just a text field
//   --XyZ
//   Content-Disposition: form-data; name="file"; filename="cat.png"
//   Content-Type: image/png
//
//   <the bytes of cat.png>
//   --XyZ--
//
// Each part starts with "--" + boundary, has its own small header section and an
// empty line, then its content. "--" + boundary + "--" ends the body.

// True if the Content-Type header value is "multipart/form-data" (with any parameters).
bool isMultipartForm(const std::string &contentType);

// Returns the boundary from a multipart Content-Type header value
// ("multipart/form-data; boundary=XyZ" -> "XyZ"), or "" if it has none.
std::string findBoundary(const std::string &contentType);

// Splits a multipart/form-data body into its file parts and adds them to `files`.
// Parts without a file name (normal text fields, or a file input left empty) are
// skipped. Returns false if the body does not follow the format above.
bool parseMultipart(const std::string &body, const std::string &boundary,
    std::vector<UploadedFile> &files);
