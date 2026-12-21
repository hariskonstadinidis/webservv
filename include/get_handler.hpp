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

// Handles a GET and returns the full response. The URL becomes a path on disk by
// swapping the location's path for its root:
//   location /uploads { root uploads; }    /uploads/cat.png  ->  uploads/cat.png
//
//   file                                        200 with its contents
//   file that can't be read                     403
//   directory, URL without a trailing '/'       301 to the URL with the '/'
//   directory with an index file                200 with the index file
//   directory with autoindex on                 200 with a list of its entries
//   directory with neither                      403
//   nothing there, or no location matches       404
//
// `location` is null when no location matched.
std::string handleGet(const Location *location, const Request &request, const ErrorPages &pages);
