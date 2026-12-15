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

// Small helpers around stat/open/read, shared by GET (serving files) and POST
// (storing uploads).

// True if `path` exists and is a directory.
bool isDirectory(const std::string &path);

// True if `path` exists and is a regular file (not a directory, device, ...).
bool isRegularFile(const std::string &path);

// Reads the whole file at `path` into `content`. Returns false if it can't be
// opened or read (no permission, ...).
bool readWholeFile(const std::string &path, std::string &content);
