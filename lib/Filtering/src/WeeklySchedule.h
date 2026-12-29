#pragma once

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The times in a week at which something goes to another value, like the preset of a room
class WeeklySchedule final
{
public:
    static constexpr size_t MaxEntries = 32;

    struct SwitchTime
    {
        uint16_t MinuteOfWeek; // Since Monday 00:00
        uint8_t Value; // Index in the values of the schedule

        bool operator==(const SwitchTime&) const noexcept = default;
    };

    // The names of the values must outlive the schedule. Without any, it can only be empty.
    explicit WeeklySchedule(std::span<const std::string_view> values = {}) noexcept;

    std::span<const std::string_view> GetValues() const noexcept { return m_values; }

    // E.g. "12345 05:45 Day,67 08:00 Day": the days (1 is Monday, 7 is Sunday), the time and the value. Two entries
    // cannot switch at the same time. Keeps what it had when the text is invalid.
    bool TrySet(std::string_view text) noexcept;
    std::string Format() const noexcept;

    // The last switch time up to and including now, which can be in the week before; nothing when it is empty
    std::optional<SwitchTime> TryGetLastSwitchTime(const struct tm& now) const noexcept;

private:
    struct Entry
    {
        uint8_t Days; // Bit 0 is Monday
        uint16_t MinuteOfDay;
        uint8_t Value;
    };

    std::span<const std::string_view> m_values;
    std::vector<Entry> m_entries;

    std::optional<Entry> TryParseEntry(std::string_view text) const noexcept;
    std::optional<uint8_t> TryParseValue(std::string_view text) const noexcept;
};
