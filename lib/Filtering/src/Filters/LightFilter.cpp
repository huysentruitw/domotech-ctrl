#include "LightFilter.h"

#include "OnInputSchedule.h"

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

LightFilter::LightFilter(std::string_view id, IFilterStateStore* stateStore, const ILocalClock* clock) noexcept
    : Filter(FilterType::Light, id)
    , m_stateStore(stateStore)
    , m_clock(clock)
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
    DefineScheduleValues(OnInputSchedule::Values);
    LoadState();
}

void LightFilter::SetState(DigitalValue state) noexcept
{
    m_onTimeLeftIn100Ms = 0;
    m_resumeOnTimer = false;

    ControlOutputPin()->SetState(state);

    // If no feedback input is connected, use optimistic value
    if (!FeedbackInputPin()->IsConnected())
        FeedbackOutputPin()->SetState(state);
}

void LightFilter::Every100Ms() noexcept
{
    ResumeOnTimer();
    CountDownOnTimer();
    SaveStateWhenSettled();
}

void LightFilter::CountDownOnTimer() noexcept
{
    // The time starts when the on input is released, so a sensor that stays high during motion keeps it on
    if (m_onTimeLeftIn100Ms == 0 || IsOnInputActive())
        return;

    if (--m_onTimeLeftIn100Ms == 0)
        SetState(DigitalValue(false));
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

        if (!state)
            m_onTimeLeftIn100Ms = 0;
    }
    else if (pin == OnInputPin())
    {
        if (IsOnInputActive())
            OnPulseOnOnInput();
    }
    else if (pin == OffInputPin())
    {
        if (pin.GetStateAs<DigitalValue>() == DigitalValue(true))
            SetState(DigitalValue(false));
    }
}

bool LightFilter::IsOnInputActive() const noexcept
{
    return OnInputPin()->GetStateAs<DigitalValue>() && OnInputSchedule::IsEnabled(GetSchedule(), m_clock);
}

void LightFilter::OnPulseOnOnInput() noexcept
{
    // A light that was switched on by hand has no timer running, and must stay on
    const bool isOn = ControlOutputPin()->GetStateAs<DigitalValue>();
    const bool useTimer = !isOn || m_onTimeLeftIn100Ms > 0;

    SetState(DigitalValue(true));

    if (useTimer)
        m_onTimeLeftIn100Ms = static_cast<uint32_t>(GetSetting(OnDurationSetting) * 10);
}

void LightFilter::ResumeOnTimer() noexcept
{
    if (!m_resumeOnTimer)
        return;

    m_resumeOnTimer = false;

    const auto onTime = static_cast<uint32_t>(GetSetting(OnDurationSetting) * 10);
    if (onTime == 0)
        return;

    // With feedback connected, the module tells whether the light is still on. Without it, switch it on again:
    // a light that counts as off would never be switched off when the time is over
    if (!FeedbackInputPin()->IsConnected())
        SetState(DigitalValue(true));

    m_onTimeLeftIn100Ms = onTime;
}

void LightFilter::LoadState() noexcept
{
    if (!m_stateStore)
        return;

    m_stateStore->LoadState(GetId(),
        [&](std::string_view key, std::string_view value)
        {
            if (key == "OnTimer")
                m_savedOnTimerRunning = value == "Running";
        });

    // Resumes on the first tick, as the settings and connections are not known yet
    m_resumeOnTimer = m_savedOnTimerRunning;
}

void LightFilter::SaveStateWhenSettled() noexcept
{
    const bool onTimerRunning = m_onTimeLeftIn100Ms > 0;
    if (!m_stateStore || onTimerRunning == m_savedOnTimerRunning)
    {
        m_unsavedForIn100Ms = 0;
        return;
    }

    if (++m_unsavedForIn100Ms < SaveDelayIn100Ms)
        return;

    m_unsavedForIn100Ms = 0;
    m_savedOnTimerRunning = onTimerRunning;

    // Not the time that is left: that would have to be saved all the time
    m_stateStore->SaveState(GetId(),
        [&](IniWriter& iniWriter)
        {
            iniWriter.WriteKeyValue("OnTimer", onTimerRunning ? "Running" : "Stopped");
        });
}
