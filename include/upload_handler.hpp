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

// Handles a complete POST to a location with an upload_store and returns the response.
// - multipart/form-data: every file in the form is stored under the name the client gave it.
// - anything else: the body is the file, named after the last part of the URL
//   ("/uploads/cat.png"), or "upload" if the URL has none.
// Answers 201 with the stored names, 400 for a broken form or unusable name, 413 for
// too many files, 500 if the directory is missing or a file can't be written.
// checkPost() must have accepted the request first.
std::string handleUpload(const Location &location, const Request &request, const ErrorPages &pages);
