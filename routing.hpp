/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   routing.hpp                                        :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: hariskon <hariskonstadinidis@gmail.com>    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/14 15:37:25 by hariskon          #+#    #+#             */
/*   Updated: 2026/12/14 15:37:27 by hariskon         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#pragma once

#include <string>

#include "config.hpp"
#include "listeners.hpp"

const ServerConfig *findServer(const Listener &listener, const std::string &hostHeader);
const Location *findLocation(const ServerConfig &server, const std::string &path);
bool allowsMethod(const Location &location, const std::string &method);
