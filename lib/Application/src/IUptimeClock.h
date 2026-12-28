#pragma once

#include <cstdint>

// Never jumps, and is always known, unlike the time of day
class IUptimeClock
{
public:
    virtual ~IUptimeClock() noexcept = default;

    virtual uint32_t GetSecondsSinceStart() const noexcept = 0;
};
