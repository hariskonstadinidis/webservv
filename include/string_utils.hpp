#pragma once

#include <cctype>
#include <string>

// Lowercased copy (ASCII). The cast avoids undefined behaviour for bytes >= 128.
inline std::string toLower(std::string text)
{
    for (char &c : text)
        c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return text;
}
