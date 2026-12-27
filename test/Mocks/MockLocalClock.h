#pragma once

#include <ILocalClock.h>

// The time stands still until a test changes it
class MockLocalClock final : public ILocalClock
{
public:
    std::optional<uint16_t> MinuteOfWeek;

    // Day 0 is Monday
    void Set(int day, int hours, int minutes) { MinuteOfWeek = day * MinutesPerDay + hours * 60 + minutes; }

    std::optional<uint16_t> TryGetMinuteOfWeek() const noexcept override { return MinuteOfWeek; }
};
