/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   upload_storage.hpp                                 :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lpieck <lpieck@student.codam.nl>           +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/14 16:45:57 by lpieck            #+#    #+#             */
/*   Updated: 2026/12/14 16:45:57 by lpieck           ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#pragma once

#include <string>

// Turns a file name chosen by the client into one that is safe to put inside the
// upload directory. Only the part after the last '/' or '\' is kept, so
// "../../etc/passwd" becomes "passwd" and "C:\photos\cat.png" becomes "cat.png".
// Returns "" when nothing usable is left ("", "." or "..").
std::string safeFileName(const std::string &name);

// True if `path` exists and is a directory.
bool isDirectory(const std::string &path);

// Writes `content` to a NEW file `wantedName` inside `directory`. An existing file is
// never overwritten: if "cat.png" exists, it tries "cat_1.png", "cat_2.png", ...
// On success returns true and sets `savedName` to the name that was used.
// Returns false if the file could not be created or written.
bool saveNewFile(const std::string &directory, const std::string &wantedName,
    const std::string &content, std::string &savedName);
