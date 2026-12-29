#pragma once

#include <IUptimeClock.h>

// The time stands still until a test changes it
class MockUptimeClock final : public IUptimeClock
{
public:
    uint32_t SecondsSinceStart = 0;

    uint32_t GetSecondsSinceStart() const noexcept override { return SecondsSinceStart; }
};
