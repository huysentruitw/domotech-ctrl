#include "DigitalPassthroughFilter.h"

#include <PinFactory.h>

DigitalPassthroughFilter::DigitalPassthroughFilter(std::string_view id) noexcept
    : Filter(FilterType::DigitalPassthrough, id)
{
    m_inputPins = {
        PinFactory::CreateInputPin<DigitalValue>("Input", this)
    };

    m_outputPins = {
        PinFactory::CreateOutputPin<DigitalValue>("Output")
    };
}

void DigitalPassthroughFilter::OnPinStateChanged(const Pin& pin) noexcept
{
    if (pin == InputPin())
    {
        const auto state = pin.GetStateAs<DigitalValue>();
        OutputPin()->SetState(state);
    }
}
