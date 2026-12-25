#pragma once

#include <IPinObserver.h>

#include "Filter.h"

#include <memory>
#include <optional>

class TemperatureSensorFilter final : public Filter, private IPinObserver
{
public:
    TemperatureSensorFilter(std::string_view id = {}) noexcept;

    std::optional<float> GetTemperature() const noexcept;

    std::weak_ptr<Pin> GetStateChangedPin() const noexcept;
    std::weak_ptr<Pin> GetTemperatureInputPin() const noexcept { return m_inputPins[0]; }

private:
    const std::shared_ptr<Pin> m_stateChangedPin;
    std::optional<float> m_temperature;

    void OnPinStateChanged(const Pin& pin) noexcept override;
};
