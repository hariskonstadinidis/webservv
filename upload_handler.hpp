/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   upload_handler.hpp                                 :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lpieck <lpieck@student.codam.nl>           +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/14 16:45:57 by lpieck            #+#    #+#             */
/*   Updated: 2026/12/14 16:45:57 by lpieck           ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#pragma once

#include <string>

#include "config.hpp"
#include "request_parser.hpp"

// Handles a complete POST request (headers and body) to a location with an
// upload_store, and returns the full HTTP response to send back.
//
// - "multipart/form-data" body (a browser form, `curl -F`): every file in the form
//   is stored under the file name the client gave it.
// - any other body (`curl --data-binary @cat.png .../uploads/cat.png`): the body
//   itself is the file, named after the last part of the URL ("cat.png"), or
//   "upload" when the URL has none (".../uploads/").
//
// Responses: 201 Created with the stored names; 400 for a broken multipart body or
// an unusable file name; 500 when the upload directory is missing or a file can't be
// written.
// checkPost() must have accepted the request first (it makes sure that POST is
// allowed and that location.uploadStore is set).
std::string handleUpload(const Location &location, const Request &request, const ErrorPages &pages);
