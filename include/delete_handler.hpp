/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   delete_handler.hpp                                 :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: hkonstan <hkonstan@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/17 13:56:59 by hkonstan          #+#    #+#             */
/*   Updated: 2026/12/17 15:28:31 by hkonstan         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#pragma once

#include <string>
#include "config.hpp"
#include "request_parser.hpp"

// Handles a DELETE: removes the file the URL maps to and answers 204.
// 404 if it doesn't exist, 403 for a directory or a file that can't be removed.
std::string handleDelete(const Location *location, const Request &request, const ErrorPages &pages);
