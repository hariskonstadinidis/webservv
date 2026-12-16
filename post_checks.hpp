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

// Checks a POST request right after its headers arrived, before any of its body is
// read. An upload that can never succeed is refused straight away, instead of first
// receiving (possibly megabytes of) a body that would be thrown away.
//
// The location already allows POST: client.cpp answers 405 before calling this.
// Returns 200 if the body should be read, otherwise the error status to answer with:
//   403  no location matches the path, or the location has no upload_store
//   411  the request has neither Content-Length nor Transfer-Encoding: chunked,
//        so there is no way to know how long the body is
int checkPost(const Request &request, const Location *location);

// Builds the full 405 response for `location`: the normal error page plus the
// "Allow" header that HTTP requires on a 405, e.g. "Allow: GET, DELETE".
std::string buildMethodNotAllowedResponse(const Location &location);
