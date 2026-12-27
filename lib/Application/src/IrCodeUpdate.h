#pragma once

#include "NumberUtilities.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

struct IrCodeUpdate
{
    uint8_t Output;
    std::string Code; // As in Modules.ini
};

// "IrCode.6" → 6, the output of the code
inline std::optional<uint8_t> TryParseIrCodeKey(std::string_view key) noexcept
{
    constexpr std::string_view Prefix = "IrCode.";
    if (!key.starts_with(Prefix))
        return std::nullopt;

    const auto output = NumberUtilities::ParseInt(key.substr(Prefix.size()));
    return output && *output >= 0 && *output <= UINT8_MAX ? std::optional((uint8_t)*output) : std::nullopt;
}
