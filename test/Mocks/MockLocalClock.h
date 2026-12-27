#pragma once

#include <ILocalClock.h>

// The time stands still until a test changes it
class MockLocalClock final : public ILocalClock
{
public:
    std::optional<struct tm> LocalTime;

    // Day 0 is Monday
    void Set(int day, int hours, int minutes)
    {
        struct tm time = {};
        time.tm_wday = (day + 1) % 7; // Counts from Sunday
        time.tm_hour = hours;
        time.tm_min = minutes;
        LocalTime = time;
    }

    std::optional<struct tm> TryGetLocalTime() const noexcept override { return LocalTime; }
};
