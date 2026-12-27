#include "ClimateSchedule.h"

#include <algorithm>
#include <cstdio>

namespace
{
    constexpr uint8_t DaysPerWeek = 7;
    constexpr int MinutesPerDay = 24 * 60;
    constexpr int MinutesPerWeek = DaysPerWeek * MinutesPerDay;

    int GetMinuteOfWeek(const struct tm& time) noexcept
    {
        const int day = (time.tm_wday + 6) % DaysPerWeek; // tm_wday counts from Sunday
        return day * MinutesPerDay + time.tm_hour * 60 + time.tm_min;
    }

    std::optional<uint8_t> TryParseDays(std::string_view text) noexcept
    {
        uint8_t days = 0;
        for (const char c : text)
        {
            if (c < '1' || c > '7')
                return std::nullopt;

            const uint8_t day = 1 << (c - '1');
            if (days & day)
                return std::nullopt;

            days |= day;
        }

        return days ? std::optional<uint8_t>(days) : std::nullopt;
    }

    // "05:45"
    std::optional<uint16_t> TryParseTime(std::string_view text) noexcept
    {
        const auto isDigit = [&](size_t index) { return text[index] >= '0' && text[index] <= '9'; };
        if (text.length() != 5 || text[2] != ':' || !isDigit(0) || !isDigit(1) || !isDigit(3) || !isDigit(4))
            return std::nullopt;

        const int hours = (text[0] - '0') * 10 + (text[1] - '0');
        const int minutes = (text[3] - '0') * 10 + (text[4] - '0');
        return hours < 24 && minutes < 60 ? std::optional<uint16_t>(hours * 60 + minutes) : std::nullopt;
    }

    std::optional<ClimatePreset> TryParsePreset(std::string_view text) noexcept
    {
        if (text == "Day")
            return ClimatePreset::Day;
        if (text == "Night")
            return ClimatePreset::Night;
        return std::nullopt;
    }
}

std::optional<ClimateSchedule> ClimateSchedule::TryParse(std::string_view text) noexcept
{
    ClimateSchedule schedule;
    bool hasMore = !text.empty();

    while (hasMore)
    {
        const size_t comma = text.find(',');
        const auto entry = TryParseEntry(text.substr(0, comma));
        hasMore = comma != std::string_view::npos;
        if (hasMore)
            text.remove_prefix(comma + 1);

        if (!entry || schedule.m_entries.size() == MaxEntries)
            return std::nullopt;

        const bool overlaps = std::any_of(schedule.m_entries.begin(), schedule.m_entries.end(),
            [&](const Entry& other) { return other.MinuteOfDay == entry->MinuteOfDay && (other.Days & entry->Days); });
        if (overlaps)
            return std::nullopt;

        schedule.m_entries.push_back(*entry);
    }

    return schedule;
}

std::optional<ClimateSchedule::Entry> ClimateSchedule::TryParseEntry(std::string_view text) noexcept
{
    const size_t firstSpace = text.find(' ');
    const size_t lastSpace = text.rfind(' ');
    if (firstSpace == lastSpace)
        return std::nullopt;

    const auto days = TryParseDays(text.substr(0, firstSpace));
    const auto minuteOfDay = TryParseTime(text.substr(firstSpace + 1, lastSpace - firstSpace - 1));
    const auto preset = TryParsePreset(text.substr(lastSpace + 1));
    if (!days || !minuteOfDay || !preset)
        return std::nullopt;

    return Entry { .Days = *days, .MinuteOfDay = *minuteOfDay, .Preset = *preset };
}

std::string ClimateSchedule::Format() const noexcept
{
    std::string text;
    for (const auto& entry : m_entries)
    {
        if (!text.empty())
            text.push_back(',');

        for (uint8_t day = 0; day < DaysPerWeek; day++)
        {
            if (entry.Days & (1 << day))
                text.push_back('1' + day);
        }

        char time[16];
        snprintf(time, sizeof(time), " %02u:%02u ", entry.MinuteOfDay / 60u, entry.MinuteOfDay % 60u);
        text.append(time).append(entry.Preset == ClimatePreset::Day ? "Day" : "Night");
    }

    return text;
}

std::optional<ClimateSchedule::SwitchTime> ClimateSchedule::TryGetLastSwitchTime(const struct tm& now) const noexcept
{
    const int minuteOfWeek = GetMinuteOfWeek(now);
    std::optional<SwitchTime> last;
    int minutesSinceLast = 0;

    for (const auto& entry : m_entries)
    {
        for (uint8_t day = 0; day < DaysPerWeek; day++)
        {
            if (!(entry.Days & (1 << day)))
                continue;

            const int switchMinute = day * MinutesPerDay + entry.MinuteOfDay;
            const int minutesSince = (minuteOfWeek - switchMinute + MinutesPerWeek) % MinutesPerWeek;
            if (last && minutesSince >= minutesSinceLast)
                continue;

            last = SwitchTime { .MinuteOfWeek = static_cast<uint16_t>(switchMinute), .Preset = entry.Preset };
            minutesSinceLast = minutesSince;
        }
    }

    return last;
}
