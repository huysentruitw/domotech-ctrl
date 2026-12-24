#include "SwitchFilter.h"

#include <PinFactory.h>

namespace
{
    constexpr SettingDescriptor Settings[] =
    {
        // How long a pulse on the on input keeps it on; 0 means until something switches it off
        { .Name = "OnDuration", .Unit = SettingUnit::Seconds, .Default = 0.0f, .Min = 0.0f, .Max = 86400.0f, .Step = 1.0f },
    };

    constexpr size_t OnDurationSetting = 0;
}

SwitchFilter::SwitchFilter(std::string_view id) noexcept
    : Filter(FilterType::Switch, id)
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

    DefineSettings(Settings);
}

void SwitchFilter::SetState(DigitalValue state) noexcept
{
    m_onTimeLeftIn100Ms = 0;

    ControlOutputPin()->SetState(state);

    // If no feedback input is connected, use optimistic value
    if (!FeedbackInputPin()->IsConnected())
        FeedbackOutputPin()->SetState(state);
}

void SwitchFilter::Every100Ms() noexcept
{
    // The time starts when the on input is released, so a sensor that stays high during motion keeps it on
    if (m_onTimeLeftIn100Ms == 0 || OnInputPin()->GetStateAs<DigitalValue>())
        return;

    if (--m_onTimeLeftIn100Ms == 0)
        SetState(DigitalValue(false));
}

void SwitchFilter::OnPinStateChanged(const Pin& pin) noexcept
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

        if (!state)
            m_onTimeLeftIn100Ms = 0;
    }
    else if (pin == OnInputPin())
    {
        if (pin.GetStateAs<DigitalValue>() == DigitalValue(true))
            OnPulseOnOnInput();
    }
    else if (pin == OffInputPin())
    {
        if (pin.GetStateAs<DigitalValue>() == DigitalValue(true))
            SetState(DigitalValue(false));
    }
}

void SwitchFilter::OnPulseOnOnInput() noexcept
{
    // A switch that was switched on by hand has no timer running, and must stay on
    const bool isOn = ControlOutputPin()->GetStateAs<DigitalValue>();
    const bool useTimer = !isOn || m_onTimeLeftIn100Ms > 0;

    SetState(DigitalValue(true));

    if (useTimer)
        m_onTimeLeftIn100Ms = static_cast<uint32_t>(GetSetting(OnDurationSetting) * 10);
}
