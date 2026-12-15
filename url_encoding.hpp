/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   url_encoding.hpp                                   :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lpieck <lpieck@student.codam.nl>           +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/15 11:55:40 by lpieck            #+#    #+#             */
/*   Updated: 2026/12/15 11:55:40 by lpieck           ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#pragma once

#include <string>

// Percent-encodes a path so it can be put in a URL (a link, or a Location header):
//   "/uploads/my cat.png" -> "/uploads/my%20cat.png"
// Letters, digits, "-._~" and '/' stay as they are; every other byte becomes "%XX".
// This is the opposite of the percent-decoding the request parser does.
std::string percentEncode(const std::string &path);

// Escapes text so it can be put inside an HTML page without being read as HTML:
//   "<b>" -> "&lt;b&gt;"
// Needed for file names in a directory listing: an uploaded file could be called
// "<script>...</script>.txt".
std::string htmlEscape(const std::string &text);
