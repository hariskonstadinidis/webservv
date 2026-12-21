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

// Builds the autoindex page for a directory: a link for each entry, with a '/' after
// subdirectories. `directoryPath` is the folder on disk, `urlPath` the URL asked for
// (ends in '/', so the relative links resolve under it). False if it can't be opened.
bool buildDirectoryListing(const std::string &directoryPath, const std::string &urlPath,
    std::string &html);
