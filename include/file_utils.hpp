/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   file_utils.hpp                                     :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lpieck <lpieck@student.codam.nl>           +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/15 11:55:40 by lpieck            #+#    #+#             */
/*   Updated: 2026/12/15 11:55:40 by lpieck           ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#pragma once

#include <string>

#include "config.hpp"

// Helpers around stat/open/read, shared by GET, DELETE, CGI and uploads.

bool isDirectory(const std::string &path);
bool isRegularFile(const std::string &path);

// Reads the whole file into `content`. False if it can't be opened or read.
bool readWholeFile(const std::string &path, std::string &content);

// Swaps the location's path in the URL for its root:
//   location "/uploads", root "www/uploads", URL "/uploads/cat.png" -> "www/uploads/cat.png"
// The parser has already refused ".." segments, so the result stays inside the root.
std::string pathOnDisk(const Location &location, const std::string &urlPath);
