#pragma once

#include "BusDriver.h"
#include "IDiagnosticEventListener.h"
#include "ScanResponse.h"

#include <Lock.h>

#include <cstdint>

class Bus
{
public:
    Bus(const BusDriver& driver, IDiagnosticEventListener& diagnosticEventListener) noexcept;
    virtual ScanResponse Exchange(const uint8_t address, const uint16_t data, const bool forceDataExchange, const uint8_t retries = 2) const noexcept;

private:
    const BusDriver& m_driver;
    IDiagnosticEventListener& m_diagnosticEventListener;
    const Lock m_syncRoot;

    ScanResponse ExchangeInternal(const uint8_t address, const uint16_t data, const bool forceDataExchange) const noexcept;
};
