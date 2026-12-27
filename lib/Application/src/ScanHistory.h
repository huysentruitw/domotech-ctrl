#pragma once

#include <ScanCounters.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// How well the modules could be polled, for each minute of the last 24 hours since the controller started
class ScanHistory final
{
public:
    static constexpr size_t MaxMinutes = 24 * 60;

    void Add(const ScanCounters& counters) noexcept;
    void Every100Ms() noexcept;

    // One line per finished minute, the oldest first. Tells how long ago a minute ended instead of the time of day, which
    // may not be known yet
    std::string Describe() const noexcept;

private:
    static constexpr uint16_t MinuteIn100Ms = 60 * 10;

    struct Minute
    {
        uint16_t Scans;
        uint16_t Retries;
        uint16_t Failures;
    };

    ScanCounters m_current;
    uint16_t m_timeIn100Ms = 0; // Since the last finished minute

    std::vector<Minute> m_minutes; // Not an array: the Manager is a global, so that would take scarce internal RAM
    size_t m_oldest = 0; // Only moves once there are MaxMinutes, the next minute then replaces this one
};
