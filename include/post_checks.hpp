/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   post_checks.hpp                                    :+:      :+:    :+:   */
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

// Refuses a POST that can't succeed right after its headers, before its body is read.
// Returns 200 to go on, otherwise the status to answer with:
//   403  no location matches, or the location has no upload_store
//   411  no Content-Length and not chunked, so the body length is unknown
// (client.cpp has already answered 405 if the location doesn't allow POST.)
int checkPost(const Request &request, const Location *location);

// The 405 response for `location`, with the "Allow: GET, DELETE" header HTTP requires.
std::string buildMethodNotAllowedResponse(const Location &location);
