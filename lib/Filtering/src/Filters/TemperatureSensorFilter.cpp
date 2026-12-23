#include "TemperatureSensorFilter.h"

#include <PinFactory.h>

TemperatureSensorFilter::TemperatureSensorFilter(std::string_view id) noexcept
    : Filter(FilterType::TemperatureSensor, id)
    , m_stateChangedPin(PinFactory::CreateOutputPin<DigitalValue>("StateChanged"))
{
    m_inputPins = {
        PinFactory::CreateInputPin<TemperatureValue>("Temperature", this),
    };
}

std::optional<float> TemperatureSensorFilter::GetTemperature() const noexcept
{
    return m_temperature;
}

std::weak_ptr<Pin> TemperatureSensorFilter::GetStateChangedPin() const noexcept
{
    return m_stateChangedPin;
}

void TemperatureSensorFilter::OnPinStateChanged(const Pin& pin) noexcept
{
    // Only a change is a reading: a module that hasn't read its sensor yet still holds the default 0.0
    const auto temperature = pin.GetStateAs<TemperatureValue>();
    m_temperature = pin.IsConnected() && temperature.IsKnown()
        ? std::optional<float>(static_cast<float>(temperature))
        : std::nullopt;

    m_stateChangedPin->SetState(DigitalValue(!m_stateChangedPin->GetStateAs<DigitalValue>()));
}
