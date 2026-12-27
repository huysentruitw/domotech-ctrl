#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

// The code of a key on a remote control: the lengths of its pulses and pauses, relative to the longest one, which is 15.
// Stored as one hexadecimal digit per length.
class IrCode final
{
public:
    static constexpr size_t MaxLengths = 52;

    static std::optional<IrCode> TryParse(std::string_view text) noexcept;
    std::string Format() const noexcept;

    bool Add(uint8_t length) noexcept;
    bool IsEmpty() const noexcept { return m_count == 0; }

    // The lengths of the same key vary a little each time it is pressed
    bool Matches(const IrCode& received) const noexcept;
    bool StartsWith(const IrCode& received) const noexcept;

private:
    std::array<uint8_t, MaxLengths> m_lengths{};
    size_t m_count = 0;
};
