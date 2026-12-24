#pragma once

#include <cmath>
#include <cstdint>
#include <string_view>

enum class SettingUnit : uint8_t
{
    Seconds,
    Celsius,
    Percent,
};

constexpr std::string_view GetSettingUnitName(SettingUnit unit) noexcept
{
    switch (unit)
    {
        case SettingUnit::Seconds: return "Seconds";
        case SettingUnit::Celsius: return "Celsius";
        case SettingUnit::Percent: return "Percent";
    }

    return "Unknown";
}

struct SettingDescriptor
{
    std::string_view Name;
    SettingUnit Unit;
    float Default;
    float Min;
    float Max;
    float Step;

    bool IsValid(float value) const noexcept
    {
        if (!std::isfinite(value) || value < Min || value > Max)
            return false;

        const float steps = (value - Min) / Step;
        return std::fabs(steps - std::round(steps)) < 0.001f;
    }
};
