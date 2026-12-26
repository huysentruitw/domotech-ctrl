#pragma once

#include <Pin.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

// Human readable names of module pins, stored in Modules.ini as "Input.0=Living" / "Output.3=Hall"

struct PinNameUpdate
{
    PinDirection Direction;
    uint8_t Index;
    std::string Name; // Empty clears the name
};

struct PinNameKey
{
    PinDirection Direction;
    uint8_t Index;
};

constexpr size_t MaxPinNameLength = 32;

// "Input.0" → { Input, 0 }, "Output.12" → { Output, 12 }
constexpr std::optional<PinNameKey> TryParsePinNameKey(std::string_view key) noexcept
{
    PinDirection direction;
    if (key.starts_with("Input."))
    {
        direction = PinDirection::Input;
        key.remove_prefix(6);
    }
    else if (key.starts_with("Output."))
    {
        direction = PinDirection::Output;
        key.remove_prefix(7);
    }
    else
    {
        return std::nullopt;
    }

    if (key.empty() || key.size() > 3)
        return std::nullopt;

    unsigned index = 0;
    for (const char c : key)
    {
        if (c < '0' || c > '9')
            return std::nullopt;
        index = index * 10 + (c - '0');
    }

    if (index > UINT8_MAX)
        return std::nullopt;

    return PinNameKey { .Direction = direction, .Index = (uint8_t)index };
}

// Also for the names of modules. Names must survive the INI files (trimmed values, one line) and the descriptor format "<name>,<value type>"
constexpr bool IsValidPinName(std::string_view name) noexcept
{
    if (name.size() > MaxPinNameLength)
        return false;

    if (!name.empty() && (name.front() == ' ' || name.back() == ' '))
        return false;

    for (const char c : name)
    {
        if ((unsigned char)c < 0x20 || c == 0x7F || c == ',')
            return false;
    }

    return true;
}
