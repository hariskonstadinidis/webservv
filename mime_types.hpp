/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   mime_types.hpp                                     :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lpieck <lpieck@student.codam.nl>           +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/15 11:55:40 by lpieck            #+#    #+#             */
/*   Updated: 2026/12/15 11:55:40 by lpieck           ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#pragma once

#include <string>

// Returns the Content-Type to send for a file, based on its extension:
//   "index.html" -> "text/html", "cat.png" -> "image/png"
// The browser uses it to decide what to do with the response (render a page, show
// an image, ...). Unknown extensions get "application/octet-stream", which means
// "just bytes": browsers offer to download those.
std::string contentTypeFor(const std::string &path);
