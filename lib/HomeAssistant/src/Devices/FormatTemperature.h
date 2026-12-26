#pragma once

#include <cstdio>
#include <optional>
#include <string>

// "None" tells Home Assistant that there is no reading
inline std::string FormatTemperature(std::optional<float> temperature) noexcept
{
    if (!temperature)
        return "None";

    char text[16];
    snprintf(text, sizeof(text), "%.1f", *temperature);
    return text;
}
