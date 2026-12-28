#pragma once

#include <cstdint>

class IUptimeClock
{
public:
    virtual ~IUptimeClock() noexcept = default;

    virtual uint32_t GetSecondsSinceStart() const noexcept = 0;
};
