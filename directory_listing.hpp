/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   directory_listing.hpp                              :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lpieck <lpieck@student.codam.nl>           +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/15 11:55:40 by lpieck            #+#    #+#             */
/*   Updated: 2026/12/15 11:55:40 by lpieck           ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#pragma once

#include <string>

// Builds the HTML page that `autoindex on` shows for a directory: a list of links,
// one per entry, with a '/' after the names of subdirectories:
//
//   Index of /uploads/
//     ../
//     cat.png
//     photos/
//
// `directoryPath` is where the directory is on disk ("uploads"), `urlPath` is the
// URL that was asked for ("/uploads/", always ending in '/'). The links are relative
// ("cat.png"), so the browser adds them to the URL it is on.
// Returns false if the directory can't be opened.
bool buildDirectoryListing(const std::string &directoryPath, const std::string &urlPath,
    std::string &html);
