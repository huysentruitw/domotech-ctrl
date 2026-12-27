#pragma once

#include <ctime>
#include <optional>

class ILocalClock
{
public:
    virtual ~ILocalClock() = default;

    // Nothing while the time is not known yet
    virtual std::optional<struct tm> TryGetLocalTime() const noexcept = 0;
};
