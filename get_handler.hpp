/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   get_handler.hpp                                    :+:      :+:    :+:   */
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
#include "request_parser.hpp"

// Handles a GET request and returns the full HTTP response to send back.
//
// The URL is turned into a path on disk by swapping the location's path for its root:
//   location /uploads { root uploads; }    GET /uploads/cat.png  ->  uploads/cat.png
//   location /        { root .; }          GET /index.html       ->  ./index.html
//
// Then:
//   - a file                              -> 200 with the file's contents
//   - a directory, URL without a '/' at   -> 301 to the same URL with the '/' added,
//     the end ("/uploads")                    so relative links in the page work
//   - a directory with an index file      -> 200 with the index file
//   - a directory with autoindex on       -> 200 with a generated list of its files
//   - a directory with neither            -> 403
//   - nothing there                       -> 404
//   - a file that can't be read           -> 403
//   - no location matches the URL         -> 404
//   - the location doesn't allow GET      -> 405 with an Allow header
//
// `location` is null when no location matched.
std::string handleGet(const Location *location, const Request &request);
