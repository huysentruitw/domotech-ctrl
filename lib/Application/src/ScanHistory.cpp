#include "ScanHistory.h"

#include <LockGuard.h>

#include <cstdio>
#include <utility>

ScanHistory::ScanHistory(const IUptimeClock& clock) noexcept
    : m_clock(clock)
{
}

void ScanHistory::OnAnswered(uint8_t address, uint8_t retries) noexcept
{
    LockGuard guard(m_syncRoot);
    FinishMinutes(m_clock.GetSecondsSinceStart());

    m_current.Scans++;
    m_current.Retries += retries;
    m_failuresToCount[address] = MaxFailuresInARow;
}

void ScanHistory::OnNotAnswered(uint8_t address) noexcept
{
    LockGuard guard(m_syncRoot);
    FinishMinutes(m_clock.GetSecondsSinceStart());

    m_current.Scans++;
    if (m_failuresToCount[address] == 0)
        return;

    m_failuresToCount[address]--;
    m_current.Failures++;
}

void ScanHistory::FinishMinutes(uint32_t secondsSinceStart) noexcept
{
    // More than one when there were no scans for a while
    for (; m_finishedMinutes < secondsSinceStart / 60; m_finishedMinutes++)
        AddMinute(std::exchange(m_current, {}));
}

void ScanHistory::AddMinute(const Minute& minute) noexcept
{
    if (m_minutes.size() < MaxMinutes)
    {
        m_minutes.push_back(minute);
        return;
    }

    m_minutes[m_oldest] = minute;
    m_oldest = (m_oldest + 1) % MaxMinutes;
}

std::string ScanHistory::Describe() noexcept
{
    constexpr size_t TypicalLineLength = 8;

    std::vector<Minute> minutes;
    size_t oldest;
    size_t secondsSinceLast;
    {
        // Writing a full day takes a while, so only copy it while the bus has to wait
        LockGuard guard(m_syncRoot);
        const uint32_t secondsSinceStart = m_clock.GetSecondsSinceStart();
        FinishMinutes(secondsSinceStart);

        minutes = m_minutes;
        oldest = m_oldest;
        secondsSinceLast = secondsSinceStart % 60;
    }

    std::string text = "SecondsAgo=" + std::to_string(secondsSinceLast) + "\nScans,Retries,Failures\n";
    text.reserve(text.size() + minutes.size() * TypicalLineLength);

    char line[24];
    for (size_t i = 0; i < minutes.size(); i++)
    {
        const auto& minute = minutes[(oldest + i) % minutes.size()];
        const char* format = minute.Failures > 0 ? "%u,%u,%u\n" : minute.Retries > 0 ? "%u,%u\n" : "%u\n";
        const int length = snprintf(line, sizeof(line), format, (unsigned)minute.Scans, (unsigned)minute.Retries, (unsigned)minute.Failures);
        text.append(line, length);
    }

    return text;
}
