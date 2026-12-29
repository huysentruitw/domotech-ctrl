#pragma once

#include "IUptimeClock.h"

#include <IDiagnosticEventListener.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// How well the modules answered, for each minute of the last 24 hours since the controller started.
// Has no lock, so reading it never makes the bus wait. This needs a single writer: the bus, which only calls while it is locked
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
    std::string Describe() const noexcept;

private:
    // One for the current minute, and one more so that a minute that starts while the history is read does not overwrite the
    // oldest one
    static constexpr size_t SlotCount = MaxMinutes + 2;

    // 16 bits is enough: at 9600 baud, the bus cannot do more than about 20,000 scans in a minute
    struct Minute
    {
        std::atomic<uint16_t> Scans = 0;
        std::atomic<uint16_t> Retries = 0;
        std::atomic<uint16_t> Failures = 0;
    };

    const IUptimeClock& m_clock;

    // By minute since the start, modulo SlotCount. Not an array: this object is a global, so that would take scarce internal RAM
    std::vector<Minute> m_slots;
    std::atomic<uint32_t> m_lastMinute = 0; // The last one with a scan. Later minutes have no slot yet

    // By address. Stays 0 until the first answer, so searching for modules at unused addresses gives no failures
    std::array<uint8_t, UINT8_MAX + 1> m_failuresToCount = {};

    Minute& StartScan() noexcept;
    static void Add(std::atomic<uint16_t>& count, uint16_t value) noexcept;
};
