#pragma once

#include "IUptimeClock.h"

#include <IDiagnosticEventListener.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// How well the modules answered in the last 24 hours since the controller started: all together for each minute, and each
// module by itself.
// Has no lock, so reading it never makes the bus wait. This needs a single writer: the bus, which only calls while it is locked
class ScanHistory final : public IDiagnosticEventListener
{
public:
    static constexpr size_t MaxHours = 24;
    static constexpr size_t MaxMinutes = MaxHours * 60;

    // The failures of a module that are counted until it answers again. It is known not to answer by then, and counting
    // more of them would hide the problems of the other modules
    static constexpr uint8_t MaxFailuresInARow = 5;

    explicit ScanHistory(const IUptimeClock& clock) noexcept;

    void OnAnswered(uint8_t address, uint8_t retries) noexcept override;
    void OnNotAnswered(uint8_t address) noexcept override;

    // One line per finished minute, the oldest first and without the zeros at the end. Starts with how long ago the last one
    // ended instead of the time of day, which may not be known yet
    std::string Describe() const noexcept;

    // One line per module, by address, with its totals of the current hour and the 23 before. The scans after the last
    // failure that is counted are left out, so a module that never answered has no line
    std::string DescribeModules() const noexcept;

private:
    // One for the current minute or hour, and one more so that one that starts while the history is read does not overwrite
    // the oldest one. The finished hours are one less than MaxHours
    static constexpr size_t MinuteSlotCount = MaxMinutes + 2;
    static constexpr size_t HourSlotCount = MaxHours + 1;

    struct Counts
    {
        std::atomic<uint32_t> Scans = 0;
        std::atomic<uint32_t> Retries = 0;
        std::atomic<uint32_t> Failures = 0;

        void Reset() noexcept;
        void AddScan(uint8_t retries, uint8_t failures) noexcept;
    };

    using CountsByAddress = std::array<Counts, UINT8_MAX + 1>;

    const IUptimeClock& m_clock;

    // By minute and by hour since the start, modulo the number of slots. Not arrays: this object is a global, so that would
    // take scarce internal RAM
    std::vector<Counts> m_minutes;
    std::vector<CountsByAddress> m_hours;
    std::atomic<uint32_t> m_lastMinute = 0; // The last one with a scan. Later minutes and hours have no slot yet

    // By address. Stays 0 until the first answer, so searching for modules at unused addresses gives no failures
    std::array<uint8_t, UINT8_MAX + 1> m_failuresToCount = {};

    // Returns the current minute, after making room for it
    uint32_t StartScan() noexcept;
    Counts& MinuteCounts(uint32_t minute) noexcept;
    Counts& ModuleCounts(uint32_t minute, uint8_t address) noexcept;
};
