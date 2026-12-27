#include "IrCode.h"

namespace
{
    constexpr std::string_view HexDigits = "0123456789ABCDEF";

    // In the NEC protocol, a length of 1 or 3 is the only difference between a 0 and a 1
    constexpr bool IsSameLength(uint8_t a, uint8_t b) noexcept
    {
        const uint8_t longest = a > b ? a : b;
        const uint8_t shortest = a > b ? b : a;
        return longest - shortest <= (longest > 6 ? 2 : 1);
    }
}

std::optional<IrCode> IrCode::TryParse(std::string_view text) noexcept
{
    IrCode code;
    for (const char c : text)
    {
        const size_t length = HexDigits.find(c);
        if (length == std::string_view::npos || !code.Add((uint8_t)length))
            return std::nullopt;
    }

    return code.IsEmpty() ? std::nullopt : std::optional(code);
}

std::string IrCode::Format() const noexcept
{
    std::string text;
    text.reserve(m_count);
    for (size_t i = 0; i < m_count; i++)
        text.push_back(HexDigits[m_lengths[i]]);

    return text;
}

bool IrCode::Add(uint8_t length) noexcept
{
    if (length == 0 || length > 15 || m_count == MaxLengths)
        return false;

    m_lengths[m_count++] = length;
    return true;
}

bool IrCode::Matches(const IrCode& received) const noexcept
{
    return m_count == received.m_count && StartsWith(received);
}

bool IrCode::StartsWith(const IrCode& received) const noexcept
{
    if (received.m_count > m_count)
        return false;

    for (size_t i = 0; i < received.m_count; i++)
    {
        if (!IsSameLength(m_lengths[i], received.m_lengths[i]))
            return false;
    }

    return true;
}
