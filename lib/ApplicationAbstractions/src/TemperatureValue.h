#pragma once

struct TemperatureValue
{
public:    
    // Unknown: not measured yet, or the module that measures it stopped answering
    constexpr TemperatureValue() noexcept = default;

    constexpr explicit TemperatureValue(float value) noexcept : m_value(value), m_isKnown(true) {}

    constexpr bool operator==(const TemperatureValue&) const noexcept = default;

    constexpr bool IsKnown() const noexcept
    {
        return m_isKnown;
    }

    constexpr explicit operator float() const noexcept
    {
        return m_value;
    }

private:    
    float m_value = 0.0f;
    bool m_isKnown = false;
};
