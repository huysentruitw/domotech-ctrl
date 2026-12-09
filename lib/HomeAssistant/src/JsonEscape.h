#pragma once

#include <cstdio>
#include <string>
#include <string_view>

inline std::string JsonEscape(std::string_view text) noexcept
{
    std::string escaped;
    escaped.reserve(text.length());

    for (const char c : text)
    {
        if (c == '"' || c == '\\')
        {
            escaped.push_back('\\');
            escaped.push_back(c);
        }
        else if (static_cast<unsigned char>(c) < 0x20)
        {
            char code[7];
            snprintf(code, sizeof(code), "\\u%04x", static_cast<unsigned>(c));
            escaped.append(code);
        }
        else
        {
            escaped.push_back(c);
        }
    }

    return escaped;
}
