#pragma once

#include <limits>

struct TemperatureValue
{
public:    
    constexpr explicit TemperatureValue(float value = 0.0f) noexcept : m_value(value) {}

    // The temperature of a sensor that stopped answering
    static constexpr TemperatureValue Unknown() noexcept
    {
        return TemperatureValue(std::numeric_limits<float>::quiet_NaN());
    }

    constexpr bool IsKnown() const noexcept
    {
        return m_value == m_value; // Only NaN differs from itself
    }

    constexpr bool operator==(const TemperatureValue& other) const noexcept
    {
        return m_value == other.m_value || (!IsKnown() && !other.IsKnown());
    }

    constexpr explicit operator float() const noexcept
    {
        return m_value;
    }

private:    
    float m_value;
};
