/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   url_encoding.cpp                                   :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lpieck <lpieck@student.codam.nl>           +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/15 11:55:40 by lpieck            #+#    #+#             */
/*   Updated: 2026/12/15 11:55:40 by lpieck           ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "url_encoding.hpp"

#include <cctype>

std::string percentEncode(const std::string &path)
{
    const char *hexDigits = "0123456789ABCDEF";
    std::string encoded;

    for (size_t i = 0; i < path.size(); i++)
    {
        unsigned char c = static_cast<unsigned char>(path[i]);

        if (isalnum(c) || c == '-' || c == '.' || c == '_' || c == '~' || c == '/')
            encoded += static_cast<char>(c);
        else
        {
            // ' ' (byte 32 = 0x20) -> "%20": the high and low 4 bits as hex digits
            encoded += '%';
            encoded += hexDigits[c / 16];
            encoded += hexDigits[c % 16];
        }
    }
    return encoded;
}

std::string htmlEscape(const std::string &text)
{
    std::string escaped;

    for (size_t i = 0; i < text.size(); i++)
    {
        if (text[i] == '&')
            escaped += "&amp;";
        else if (text[i] == '<')
            escaped += "&lt;";
        else if (text[i] == '>')
            escaped += "&gt;";
        else if (text[i] == '"')
            escaped += "&quot;";
        else
            escaped += text[i];
    }
    return escaped;
}
