#pragma once

#include <cstdint>

// Told about every scan of a module. Called while the bus is locked: return quickly, and do not use the bus
class IDiagnosticEventListener
{
public:
    virtual ~IDiagnosticEventListener() noexcept = default;

    virtual void OnAnswered(uint8_t address, uint8_t retries) noexcept = 0;

    // Not even after the retries
    virtual void OnNotAnswered(uint8_t address) noexcept = 0;
};
