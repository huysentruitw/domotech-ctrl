#include "ScanHistory.h"

#include <algorithm>
#include <cstdio>

namespace
{
    uint16_t Clamp(uint32_t count) noexcept
    {
        return static_cast<uint16_t>(std::min<uint32_t>(count, UINT16_MAX));
    }
}

void ScanHistory::Add(const ScanCounters& counters) noexcept
{
    m_current.Scans += counters.Scans;
    m_current.Retries += counters.Retries;
    m_current.Failures += counters.Failures;
}

void ScanHistory::Every100Ms() noexcept
{
    if (++m_timeIn100Ms < MinuteIn100Ms)
        return;

    const Minute minute =
    {
        .Scans = Clamp(m_current.Scans),
        .Retries = Clamp(m_current.Retries),
        .Failures = Clamp(m_current.Failures),
    };

    if (m_minutes.size() < MaxMinutes)
        m_minutes.push_back(minute);
    else
    {
        m_minutes[m_oldest] = minute;
        m_oldest = (m_oldest + 1) % MaxMinutes;
    }

    m_current = {};
    m_timeIn100Ms = 0;
}

std::string ScanHistory::Describe() const noexcept
{
    constexpr size_t TypicalLineLength = 20;

    std::string text = "SecondsAgo,Scans,Retries,Failures\n";
    text.reserve(text.size() + m_minutes.size() * TypicalLineLength);

    char line[48];
    for (size_t i = 0; i < m_minutes.size(); i++)
    {
        const auto& minute = m_minutes[(m_oldest + i) % m_minutes.size()];
        const size_t secondsAgo = (m_minutes.size() - 1 - i) * 60 + m_timeIn100Ms / 10;
        const int length = snprintf(line, sizeof(line), "%u,%u,%u,%u\n",
            (unsigned)secondsAgo, (unsigned)minute.Scans, (unsigned)minute.Retries, (unsigned)minute.Failures);
        text.append(line, length);
    }

    return text;
}
