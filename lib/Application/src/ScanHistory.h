#pragma once

#include "IUptimeClock.h"

#include <IDiagnosticEventListener.h>
#include <Lock.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// How well the modules answered, for each minute of the last 24 hours since the controller started
class ScanHistory final : public IDiagnosticEventListener
{
public:
    static constexpr size_t MaxMinutes = 24 * 60;

    // The failures of a module that are counted until it answers again. It is known not to answer by then, and counting
    // more of them would hide the problems of the other modules
    static constexpr uint8_t MaxFailuresInARow = 5;

    explicit ScanHistory(const IUptimeClock& clock) noexcept;

    void OnAnswered(uint8_t address, uint8_t retries) noexcept override;
    void OnNotAnswered(uint8_t address) noexcept override;

    // One line per finished minute, the oldest first and without the zeros at the end. Starts with how long ago the last one
    // ended instead of the time of day, which may not be known yet
    std::string Describe() noexcept;

private:
    // 16 bits is enough: at 9600 baud, the bus cannot do more than about 20,000 scans in a minute
    struct Minute
    {
        uint16_t Scans = 0;
        uint16_t Retries = 0;
        uint16_t Failures = 0;
    };

    const IUptimeClock& m_clock;
    const Lock m_syncRoot; // The bus is used by several tasks, and the web server reads the history

    Minute m_current;
    uint32_t m_finishedMinutes = 0; // Since the start, also those that are forgotten by now

    std::vector<Minute> m_minutes; // Not an array: this object is a global, so that would take scarce internal RAM
    size_t m_oldest = 0; // Only moves once there are MaxMinutes, the next minute then replaces this one

    // By address. Stays 0 until the first answer, so searching for modules at unused addresses gives no failures
    std::array<uint8_t, UINT8_MAX + 1> m_failuresToCount = {};

    void FinishMinutes(uint32_t secondsSinceStart) noexcept;
    void AddMinute(const Minute& minute) noexcept;
};
