#include "OnInputSchedule.h"

bool OnInputSchedule::IsEnabled(const WeeklySchedule& schedule, const ILocalClock* clock) noexcept
{
    const auto now = clock ? clock->TryGetLocalTime() : std::nullopt;
    const auto last = now ? schedule.TryGetLastSwitchTime(*now) : std::nullopt;
    return !last || Values[last->Value] == "Enabled";
}
