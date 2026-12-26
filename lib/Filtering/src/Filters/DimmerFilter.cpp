#include "DimmerFilter.h"

#include <PinFactory.h>

#include <algorithm>
#include <charconv>
#include <optional>
#include <string>

namespace
{
    constexpr SettingDescriptor Settings[] =
    {
        // How long a pulse on the on input keeps it on; 0 means until something switches it off
        { .Name = "OnDuration", .Unit = SettingUnit::Seconds, .Default = 0.0f, .Min = 0.0f, .Max = 86400.0f, .Step = 1.0f },
        // Brightness after a pulse on the on input; 0 means the last brightness that was set by hand
        { .Name = "OnLevel", .Unit = SettingUnit::Percent, .Default = 0.0f, .Min = 0.0f, .Max = 100.0f, .Step = 1.0f },
    };

    constexpr size_t OnDurationSetting = 0;
    constexpr size_t OnLevelSetting = 1;

    // Of a dimmer that is on, so 0 is not valid
    std::optional<uint8_t> TryParsePercentage(std::string_view text) noexcept
    {
        int percentage = 0;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), percentage);
        if (error != std::errc() || end != text.data() + text.size()
            || percentage < DimmerFilter::MinimumDimPercentage || percentage > DimmerFilter::MaximumDimPercentage)
        {
            return std::nullopt;
        }

        return static_cast<uint8_t>(percentage);
    }
}

DimmerFilter::DimmerFilter(std::string_view id, IFilterStateStore* stateStore) noexcept
    : Filter(FilterType::Dimmer, id)
    , m_stateStore(stateStore)
{
    m_inputPins = {
        PinFactory::CreateInputPin<DigitalValue>("Toggle", this),
        PinFactory::CreateInputPin<DigitalValue>("On", this),
        PinFactory::CreateInputPin<DigitalValue>("Off", this)
    };

    m_outputPins = {
        PinFactory::CreateOutputPin<DimmerControlValue>("Control"),
        PinFactory::CreateOutputPin<DigitalValue>("Feedback")
    };

    DefineSettings(Settings);
    LoadState();
}

uint8_t DimmerFilter::GetLastOnPercentage() noexcept
{
    return m_lastOnPercentage;
}

void DimmerFilter::SetState(DimmerControlValue state) noexcept
{
    m_onTimeLeftIn100Ms = 0;
    m_restorePending = false;

    if (state.GetPercentage() > 0)
        m_lastOnPercentage = state.GetPercentage();

    SetOutputs(state);
}

void DimmerFilter::SetOutputs(DimmerControlValue state) noexcept
{
    // Also when it did not change: a dimmer gives no feedback, so it can be at another level than the pin says
    if (!ControlOutputPin()->SetState(state))
        ControlOutputPin()->Resend();

    FeedbackOutputPin()->SetState(DigitalValue(state.GetPercentage() > 0));
}

void DimmerFilter::Every100Ms() noexcept
{
    RestoreState();
    CountDownOnTimer();
    HandleLongPress();
    SaveStateWhenSettled();
}

void DimmerFilter::HandleLongPress() noexcept
{
    if (!m_isPressed)
        return;

    if (!m_isLongPress && ++m_pressDurationInHundredMs >= LongPressThresholdInHundredMs)
        StartDimming();

    if (m_isLongPress)
        DimOneStep();
}

void DimmerFilter::OnPinStateChanged(const Pin& pin) noexcept
{
    // A button can be pressed before the first tick, and must then act on the restored state
    RestoreState();

    if (pin == ToggleInputPin())
    {
        if (pin.GetStateAs<DigitalValue>() == DigitalValue(true))
            OnButtonPressed();
        else
            OnButtonReleased();
    }
    else if (pin == OnInputPin())
    {
        if (pin.GetStateAs<DigitalValue>() == DigitalValue(true))
            OnPulseOnOnInput();
    }
    else if (pin == OffInputPin())
    {
        if (pin.GetStateAs<DigitalValue>() == DigitalValue(true))
            SetState(DimmerControlValue(0, 2));
    }
}

void DimmerFilter::OnPulseOnOnInput() noexcept
{
    const bool isOn = GetCurrentPercentage() > 0;

    // A dimmer that was switched on by hand has no timer running, and must stay on
    if (isOn && m_onTimeLeftIn100Ms == 0)
        return;

    if (isOn)
        m_onTimeLeftIn100Ms = static_cast<uint32_t>(GetSetting(OnDurationSetting) * 10);
    else
        SwitchOnWithTimer();
}

void DimmerFilter::SwitchOnWithTimer() noexcept
{
    // Not SetState: the toggle button keeps returning to the brightness that was set by hand
    const auto onLevel = static_cast<uint8_t>(GetSetting(OnLevelSetting));
    SetOutputs(DimmerControlValue(onLevel > 0 ? onLevel : m_lastOnPercentage, 2));

    m_onTimeLeftIn100Ms = static_cast<uint32_t>(GetSetting(OnDurationSetting) * 10);
}

void DimmerFilter::RestoreState() noexcept
{
    if (!m_restorePending)
        return;

    m_restorePending = false;

    // Also when it was off: the module keeps its level while the controller restarts, and cannot tell what it is
    if (m_stateToRestore.OnTimerRunning && GetSetting(OnDurationSetting) > 0)
        SwitchOnWithTimer();
    else
        SetOutputs(DimmerControlValue(m_stateToRestore.CurrentPercentage, 2));
}

void DimmerFilter::OnPowerLost() noexcept
{
    // Not m_savedState: the file must be updated too, or a later restart switches it on again
    m_stateToRestore.OnTimerRunning = false;
    m_stateToRestore.CurrentPercentage = 0;
}

void DimmerFilter::LoadState() noexcept
{
    if (!m_stateStore)
        return;

    m_stateStore->LoadState(GetId(),
        [&](std::string_view key, std::string_view value)
        {
            if (key == "Level")
                m_savedState.LastOnPercentage = TryParsePercentage(value).value_or(m_savedState.LastOnPercentage);
            else if (key == "Current")
                m_savedState.CurrentPercentage = TryParsePercentage(value).value_or(0);
            else if (key == "OnTimer")
                m_savedState.OnTimerRunning = value == "Running";
        });

    // The rest follows in RestoreState, as the settings and connections are not known yet
    m_lastOnPercentage = m_savedState.LastOnPercentage;
    m_previousState = m_savedState;
    m_stateToRestore = m_savedState;
}

void DimmerFilter::SaveStateWhenSettled() noexcept
{
    const State state
    {
        .LastOnPercentage = m_lastOnPercentage,
        .OnTimerRunning = m_onTimeLeftIn100Ms > 0,
        .CurrentPercentage = static_cast<uint8_t>(GetCurrentPercentage()),
    };

    if (state != m_previousState)
    {
        m_previousState = state;
        m_unchangedForIn100Ms = 0;
    }

    if (!m_stateStore || state == m_savedState || ++m_unchangedForIn100Ms < SaveDelayIn100Ms)
        return;

    m_unchangedForIn100Ms = 0;
    m_savedState = state;

    // Not the time that is left: that would have to be saved all the time
    m_stateStore->SaveState(GetId(),
        [&](IniWriter& iniWriter)
        {
            iniWriter.WriteKeyValue("Level", std::to_string(state.LastOnPercentage));
            iniWriter.WriteKeyValue("OnTimer", state.OnTimerRunning ? "Running" : "Stopped");
            iniWriter.WriteKeyValue("Current", std::to_string(state.CurrentPercentage));
        });
}

void DimmerFilter::CountDownOnTimer() noexcept
{
    // The time starts when the on input is released, so a sensor that stays high during motion keeps it on
    if (m_onTimeLeftIn100Ms == 0 || m_isPressed || OnInputPin()->GetStateAs<DigitalValue>())
        return;

    if (--m_onTimeLeftIn100Ms == 0)
        SetState(DimmerControlValue(0, 2));
}

void DimmerFilter::OnButtonPressed() noexcept
{
    m_isPressed = true;
    m_isLongPress = false;
    m_pressDurationInHundredMs = 0;
}

void DimmerFilter::OnButtonReleased() noexcept
{
    if (m_isPressed && !m_isLongPress)
        Toggle();

    m_isPressed = false;
    m_isLongPress = false;
    m_pressDurationInHundredMs = 0;
}

void DimmerFilter::Toggle() noexcept
{
    const auto isOn = GetCurrentPercentage() > 0;
    SetState(isOn ? DimmerControlValue(0, 2) : DimmerControlValue(m_lastOnPercentage, 2));
}

void DimmerFilter::StartDimming() noexcept
{
    m_isLongPress = true;
    m_dimmingDirection = ChooseDimmingDirection(GetCurrentPercentage());
}

void DimmerFilter::DimOneStep() noexcept
{
    const auto currentPercentage = GetCurrentPercentage();
    const auto step = m_dimmingDirection == DimmingDirection::Up ? DimStepPercentage : -DimStepPercentage;
    const auto newPercentage = std::clamp(currentPercentage + step, MinimumDimPercentage, MaximumDimPercentage);

    if (newPercentage != currentPercentage)
        SetState(DimmerControlValue(newPercentage, 0));
}

DimmerFilter::DimmingDirection DimmerFilter::ChooseDimmingDirection(int percentage) const noexcept
{
    if (percentage <= MinimumDimPercentage)
        return DimmingDirection::Up;

    if (percentage >= MaximumDimPercentage)
        return DimmingDirection::Down;

    return m_dimmingDirection == DimmingDirection::Up ? DimmingDirection::Down : DimmingDirection::Up;
}

int DimmerFilter::GetCurrentPercentage() const noexcept
{
    return ControlOutputPin()->GetStateAs<DimmerControlValue>().GetPercentage();
}
