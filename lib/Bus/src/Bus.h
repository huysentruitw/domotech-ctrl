#pragma once

#include "BusDriver.h"
#include "ScanCounters.h"
#include "ScanResponse.h"

#include <Lock.h>

#include <cstdint>

class Bus
{
public:
    Bus(const BusDriver& driver) noexcept;
    virtual ScanResponse Exchange(const uint8_t address, const uint16_t data, const bool forceDataExchange, const uint8_t retries = 2) const noexcept;

    // What was counted since the previous call
    ScanCounters TakeCounters() noexcept;

private:
    const BusDriver& m_driver;
    const Lock m_syncRoot;
    mutable ScanCounters m_counters; // Mutable, as Exchange is const

    ScanResponse ExchangeInternal(const uint8_t address, const uint16_t data, const bool forceDataExchange) const noexcept;
};
