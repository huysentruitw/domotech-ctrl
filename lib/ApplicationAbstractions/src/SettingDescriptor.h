#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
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

    // "<unit>,<default>,<min>,<max>,<step>", the format of the "Setting.<name>" keys in the HTTP API
    std::string Describe() const noexcept
    {
        char text[64];
        const auto unit = GetSettingUnitName(Unit);
        const int length = snprintf(text, sizeof(text), "%.*s,%g,%g,%g,%g", (int)unit.length(), unit.data(), Default, Min, Max, Step);
        return std::string(text, length);
    }
};
