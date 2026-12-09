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
    const auto& pin = TemperatureInputPin();
    if (!pin->IsConnected())
        return std::nullopt;

    return static_cast<float>(pin->GetStateAs<TemperatureValue>());
}

std::weak_ptr<Pin> TemperatureSensorFilter::GetStateChangedPin() const noexcept
{
    return m_stateChangedPin;
}

void TemperatureSensorFilter::OnPinStateChanged(const Pin&) noexcept
{
    m_stateChangedPin->SetState(DigitalValue(!m_stateChangedPin->GetStateAs<DigitalValue>()));
}
