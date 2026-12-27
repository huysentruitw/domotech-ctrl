#pragma once

#include <cstdint>
#include <optional>

class ILocalClock
{
public:
    static constexpr uint16_t MinutesPerDay = 24 * 60;
    static constexpr uint16_t MinutesPerWeek = 7 * MinutesPerDay;

    virtual ~ILocalClock() = default;

    // Minutes since Monday 00:00, local time; nothing while the time is not known yet
    virtual std::optional<uint16_t> TryGetMinuteOfWeek() const noexcept = 0;
};
