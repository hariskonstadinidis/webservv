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

// Keeps only what follows the last '/' or '\' of a client-chosen file name, so
// "../../etc/passwd" becomes "passwd". Returns "" if nothing usable is left
// ("", ".", "..", or a name with control characters).
std::string safeFileName(const std::string &name);

// Writes `content` to a new file in `directory`, never overwriting: if "cat.png"
// exists it tries "cat_1.png", "cat_2.png", ... `savedName` is the name used.
// False if the file could not be created or written.
bool saveNewFile(const std::string &directory, const std::string &wantedName,
    const std::string &content, std::string &savedName);
