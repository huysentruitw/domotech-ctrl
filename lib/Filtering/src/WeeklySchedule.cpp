#include "WeeklySchedule.h"

#include <algorithm>
#include <cstdio>
#include <utility>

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
}

WeeklySchedule::WeeklySchedule(std::span<const std::string_view> values) noexcept
    : m_values(values)
{
}

bool WeeklySchedule::TrySet(std::string_view text) noexcept
{
    std::vector<Entry> entries;
    bool hasMore = !text.empty();

    while (hasMore)
    {
        const size_t comma = text.find(',');
        const auto entry = TryParseEntry(text.substr(0, comma));
        hasMore = comma != std::string_view::npos;
        if (hasMore)
            text.remove_prefix(comma + 1);

        if (!entry || entries.size() == MaxEntries)
            return false;

        const bool overlaps = std::any_of(entries.begin(), entries.end(),
            [&](const Entry& other) { return other.MinuteOfDay == entry->MinuteOfDay && (other.Days & entry->Days); });
        if (overlaps)
            return false;

        entries.push_back(*entry);
    }

    m_entries = std::move(entries);
    return true;
}

std::optional<WeeklySchedule::Entry> WeeklySchedule::TryParseEntry(std::string_view text) const noexcept
{
    const size_t firstSpace = text.find(' ');
    const size_t lastSpace = text.rfind(' ');
    if (firstSpace == lastSpace)
        return std::nullopt;

    const auto days = TryParseDays(text.substr(0, firstSpace));
    const auto minuteOfDay = TryParseTime(text.substr(firstSpace + 1, lastSpace - firstSpace - 1));
    const auto value = TryParseValue(text.substr(lastSpace + 1));
    if (!days || !minuteOfDay || !value)
        return std::nullopt;

    return Entry { .Days = *days, .MinuteOfDay = *minuteOfDay, .Value = *value };
}

std::optional<uint8_t> WeeklySchedule::TryParseValue(std::string_view text) const noexcept
{
    const auto value = std::find(m_values.begin(), m_values.end(), text);
    return value != m_values.end() ? std::optional<uint8_t>(value - m_values.begin()) : std::nullopt;
}

std::string WeeklySchedule::Format() const noexcept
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
        text.append(time).append(m_values[entry.Value]);
    }

    return text;
}

std::optional<WeeklySchedule::SwitchTime> WeeklySchedule::TryGetLastSwitchTime(const struct tm& now) const noexcept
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

            last = SwitchTime { .MinuteOfWeek = static_cast<uint16_t>(switchMinute), .Value = entry.Value };
            minutesSinceLast = minutesSince;
        }
    }

    return last;
}
