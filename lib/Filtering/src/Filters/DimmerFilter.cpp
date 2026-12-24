#include "DimmerFilter.h"

#include <PinFactory.h>

#include <algorithm>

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
}

DimmerFilter::DimmerFilter(std::string_view id) noexcept
    : Filter(FilterType::Dimmer, id)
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
}

uint8_t DimmerFilter::GetLastOnPercentage() noexcept
{
    return m_lastOnPercentage;
}

void DimmerFilter::SetState(DimmerControlValue state) noexcept
{
    m_onTimeLeftIn100Ms = 0;

    if (state.GetPercentage() > 0)
        m_lastOnPercentage = state.GetPercentage();

    SetOutputs(state);
}

void DimmerFilter::SetOutputs(DimmerControlValue state) noexcept
{
    ControlOutputPin()->SetState(state);
    FeedbackOutputPin()->SetState(DigitalValue(state.GetPercentage() > 0));
}

void DimmerFilter::Every100Ms() noexcept
{
    CountDownOnTimer();

    if (!m_isPressed)
        return;

    if (!m_isLongPress && ++m_pressDurationInHundredMs >= LongPressThresholdInHundredMs)
        StartDimming();

    if (m_isLongPress)
        DimOneStep();
}

void DimmerFilter::OnPinStateChanged(const Pin& pin) noexcept
{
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

    if (!isOn)
    {
        // Not SetState: the toggle button keeps returning to the brightness that was set by hand
        const auto onLevel = static_cast<uint8_t>(GetSetting(OnLevelSetting));
        SetOutputs(DimmerControlValue(onLevel > 0 ? onLevel : m_lastOnPercentage, 2));
    }

    m_onTimeLeftIn100Ms = static_cast<uint32_t>(GetSetting(OnDurationSetting) * 10);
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
