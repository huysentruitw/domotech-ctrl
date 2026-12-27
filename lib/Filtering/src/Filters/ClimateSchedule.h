#pragma once

#include "ClimatePreset.h"

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The times in a week at which a room goes to another preset
class ClimateSchedule final
{
public:
    static constexpr size_t MaxEntries = 32;

    struct SwitchTime
    {
        uint16_t MinuteOfWeek; // Since Monday 00:00
        ClimatePreset Preset;
    };

    // E.g. "12345 05:45 Day,67 08:00 Day": the days (1 is Monday, 7 is Sunday), the time and the preset. Two entries
    // cannot switch at the same time.
    static std::optional<ClimateSchedule> TryParse(std::string_view text) noexcept;
    std::string Format() const noexcept;

    // The last switch time up to and including now, which can be in the week before; nothing when it is empty
    std::optional<SwitchTime> TryGetLastSwitchTime(const struct tm& now) const noexcept;

private:
    struct Entry
    {
        uint8_t Days; // Bit 0 is Monday
        uint16_t MinuteOfDay;
        ClimatePreset Preset;
    };

    std::vector<Entry> m_entries;

    static std::optional<Entry> TryParseEntry(std::string_view text) noexcept;
};
