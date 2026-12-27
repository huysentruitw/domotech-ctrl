#pragma once

#include "../ILocalClock.h"
#include "../WeeklySchedule.h"

#include <string_view>

// Limits when the on input of a light works, so that a motion sensor only switches it on at night, for example
class OnInputSchedule final
{
public:
    static constexpr std::string_view Values[] = { "Enabled", "Disabled" };

    // Also when the schedule is empty or the time is not known: rather a light too many than a dark room
    static bool IsEnabled(const WeeklySchedule& schedule, const ILocalClock* clock) noexcept;
};
