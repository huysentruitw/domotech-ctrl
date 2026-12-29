#include "ScanHistory.h"

#include <algorithm>
#include <cstdio>

namespace
{
    // Cheaper than an atomic addition, which is only needed with more than one writer
    void Add(std::atomic<uint32_t>& count, uint32_t value) noexcept
    {
        count.store(count.load(std::memory_order_relaxed) + value, std::memory_order_relaxed);
    }
}

ScanHistory::ScanHistory(const IUptimeClock& clock) noexcept
    : m_clock(clock)
    , m_minutes(MinuteSlotCount)
    , m_hours(HourSlotCount)
{
}

void ScanHistory::OnAnswered(uint8_t address, uint8_t retries) noexcept
{
    const uint32_t minute = StartScan();
    MinuteCounts(minute).AddScan(retries, 0);
    ModuleCounts(minute, address).AddScan(retries, 0);
    m_failuresToCount[address] = MaxFailuresInARow;
}

void ScanHistory::OnNotAnswered(uint8_t address) noexcept
{
    const uint32_t minute = StartScan();
    if (m_failuresToCount[address] == 0)
    {
        MinuteCounts(minute).AddScan(0, 0);
        return;
    }

    m_failuresToCount[address]--;
    MinuteCounts(minute).AddScan(0, 1);
    ModuleCounts(minute, address).AddScan(0, 1);
}

uint32_t ScanHistory::StartScan() noexcept
{
    const uint32_t currentMinute = m_clock.GetSecondsSinceStart() / 60;
    const uint32_t lastMinute = m_lastMinute.load(std::memory_order_relaxed);

    if (currentMinute != lastMinute)
    {
        // More than one when there were no scans for a while
        for (uint32_t minute = lastMinute + 1; minute <= currentMinute; minute++)
            MinuteCounts(minute).Reset();

        for (uint32_t hour = lastMinute / 60 + 1; hour <= currentMinute / 60; hour++)
        {
            for (auto& counts : m_hours[hour % HourSlotCount])
                counts.Reset();
        }

        // Only now, so a reader never sees the numbers of a day ago
        m_lastMinute.store(currentMinute, std::memory_order_release);
    }

    return currentMinute;
}

ScanHistory::Counts& ScanHistory::MinuteCounts(uint32_t minute) noexcept
{
    return m_minutes[minute % MinuteSlotCount];
}

ScanHistory::Counts& ScanHistory::ModuleCounts(uint32_t minute, uint8_t address) noexcept
{
    return m_hours[minute / 60 % HourSlotCount][address];
}

void ScanHistory::Counts::Reset() noexcept
{
    Scans.store(0, std::memory_order_relaxed);
    Retries.store(0, std::memory_order_relaxed);
    Failures.store(0, std::memory_order_relaxed);
}

void ScanHistory::Counts::AddScan(uint8_t retries, uint8_t failures) noexcept
{
    Add(Scans, 1);
    Add(Retries, retries);
    Add(Failures, failures);
}

std::string ScanHistory::Describe() const noexcept
{
    constexpr size_t TypicalLineLength = 8;

    const uint32_t secondsSinceStart = m_clock.GetSecondsSinceStart();
    const uint32_t currentMinute = secondsSinceStart / 60;
    const uint32_t firstMinute = currentMinute > MaxMinutes ? currentMinute - MaxMinutes : 0;
    const uint32_t lastMinute = m_lastMinute.load(std::memory_order_acquire);

    std::string text = "SecondsAgo=" + std::to_string(secondsSinceStart % 60) + "\nScans,Retries,Failures\n";
    text.reserve(text.size() + (currentMinute - firstMinute) * TypicalLineLength);

    char line[40];
    for (uint32_t minute = firstMinute; minute < currentMinute; minute++)
    {
        unsigned scans = 0, retries = 0, failures = 0;
        if (minute <= lastMinute)
        {
            const auto& counts = m_minutes[minute % MinuteSlotCount];
            scans = counts.Scans.load(std::memory_order_relaxed);
            retries = counts.Retries.load(std::memory_order_relaxed);
            failures = counts.Failures.load(std::memory_order_relaxed);
        }

        const char* format = failures > 0 ? "%u,%u,%u\n" : retries > 0 ? "%u,%u\n" : "%u\n";
        const int length = snprintf(line, sizeof(line), format, scans, retries, failures);
        text.append(line, length);
    }

    return text;
}

std::string ScanHistory::DescribeModules() const noexcept
{
    const uint32_t currentHour = m_clock.GetSecondsSinceStart() / 3600;
    const uint32_t firstHour = currentHour >= MaxHours ? currentHour - MaxHours + 1 : 0;
    const uint32_t lastHour = std::min<uint32_t>(currentHour, m_lastMinute.load(std::memory_order_acquire) / 60);

    std::string text = "Address,Scans,Retries,Failures\n";

    char line[48];
    for (size_t address = 0; address <= UINT8_MAX; address++)
    {
        unsigned scans = 0, retries = 0, failures = 0;
        for (uint32_t hour = firstHour; hour <= lastHour; hour++)
        {
            const auto& counts = m_hours[hour % HourSlotCount][address];
            scans += counts.Scans.load(std::memory_order_relaxed);
            retries += counts.Retries.load(std::memory_order_relaxed);
            failures += counts.Failures.load(std::memory_order_relaxed);
        }

        if (scans == 0)
            continue;

        const int length = snprintf(line, sizeof(line), "%u,%u,%u,%u\n", (unsigned)address, scans, retries, failures);
        text.append(line, length);
    }

    return text;
}
