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

// "/my cat.png" -> "/my%20cat.png". Letters, digits, "-._~" and '/' stay; every
// other byte becomes "%XX". The opposite of the parser's percent-decoding.
std::string percentEncode(const std::string &path);

// "<b>" -> "&lt;b&gt;", so file names can't inject HTML into a listing.
std::string htmlEscape(const std::string &text);
