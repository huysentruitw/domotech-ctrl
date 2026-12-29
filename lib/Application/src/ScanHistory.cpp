#include "ScanHistory.h"

#include <cstdio>

ScanHistory::ScanHistory(const IUptimeClock& clock) noexcept
    : m_clock(clock)
    , m_slots(SlotCount)
{
}

void ScanHistory::OnAnswered(uint8_t address, uint8_t retries) noexcept
{
    auto& minute = StartScan();
    Add(minute.Retries, retries);
    m_failuresToCount[address] = MaxFailuresInARow;
}

void ScanHistory::OnNotAnswered(uint8_t address) noexcept
{
    auto& minute = StartScan();
    if (m_failuresToCount[address] == 0)
        return;

    m_failuresToCount[address]--;
    Add(minute.Failures, 1);
}

ScanHistory::Minute& ScanHistory::StartScan() noexcept
{
    const uint32_t currentMinute = m_clock.GetSecondsSinceStart() / 60;
    const uint32_t lastMinute = m_lastMinute.load(std::memory_order_relaxed);

    if (currentMinute != lastMinute)
    {
        // More than one when there were no scans for a while
        for (uint32_t minute = lastMinute + 1; minute <= currentMinute; minute++)
        {
            auto& slot = m_slots[minute % SlotCount];
            slot.Scans.store(0, std::memory_order_relaxed);
            slot.Retries.store(0, std::memory_order_relaxed);
            slot.Failures.store(0, std::memory_order_relaxed);
        }

        // Only now, so a reader never sees the numbers of a day ago
        m_lastMinute.store(currentMinute, std::memory_order_release);
    }

    auto& slot = m_slots[currentMinute % SlotCount];
    Add(slot.Scans, 1);
    return slot;
}

void ScanHistory::Add(std::atomic<uint16_t>& count, uint16_t value) noexcept
{
    // Cheaper than an atomic addition, which is only needed with more than one writer
    count.store(count.load(std::memory_order_relaxed) + value, std::memory_order_relaxed);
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

    char line[24];
    for (uint32_t minute = firstMinute; minute < currentMinute; minute++)
    {
        unsigned scans = 0, retries = 0, failures = 0;
        if (minute <= lastMinute)
        {
            const auto& slot = m_slots[minute % SlotCount];
            scans = slot.Scans.load(std::memory_order_relaxed);
            retries = slot.Retries.load(std::memory_order_relaxed);
            failures = slot.Failures.load(std::memory_order_relaxed);
        }

        const char* format = failures > 0 ? "%u,%u,%u\n" : retries > 0 ? "%u,%u\n" : "%u\n";
        const int length = snprintf(line, sizeof(line), format, scans, retries, failures);
        text.append(line, length);
    }

    return text;
}
