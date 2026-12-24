#include "LightFilter.h"

#include <PinFactory.h>

LightFilter::LightFilter(std::string_view id) noexcept
    : Filter(FilterType::Light, id)
{
    m_inputPins = {
        PinFactory::CreateInputPin<DigitalValue>("Toggle", this),
        PinFactory::CreateInputPin<DigitalValue>("Feedback", this),
        PinFactory::CreateInputPin<DigitalValue>("On", this),
        PinFactory::CreateInputPin<DigitalValue>("Off", this)
    };

    m_outputPins = {
        PinFactory::CreateOutputPin<DigitalValue>("Control"),
        PinFactory::CreateOutputPin<DigitalValue>("Feedback")
    };
}

void LightFilter::SetState(DigitalValue state) noexcept
{
    ControlOutputPin()->SetState(state);

    // If no feedback input is connected, use optimistic value
    if (!FeedbackInputPin()->IsConnected())
        FeedbackOutputPin()->SetState(state);
}

void LightFilter::OnPinStateChanged(const Pin& pin) noexcept
{
    if (pin == ToggleInputPin())
    {
        if (pin.GetStateAs<DigitalValue>() == DigitalValue(true))
        {
            const auto newState = ControlOutputPin()->GetStateAs<DigitalValue>() == DigitalValue(true) ? DigitalValue(false) : DigitalValue(true);
            SetState(newState);
        }        
    }
    else if (pin == FeedbackInputPin())
    {
        const auto state = pin.GetStateAs<DigitalValue>();
        FeedbackOutputPin()->SetState(state);
        ControlOutputPin()->SetState(state);
    }
    else if (pin == OnInputPin())
    {
        if (pin.GetStateAs<DigitalValue>() == DigitalValue(true))
            SetState(DigitalValue(true));
    }
    else if (pin == OffInputPin())
    {
        if (pin.GetStateAs<DigitalValue>() == DigitalValue(true))
            SetState(DigitalValue(false));
    }
}