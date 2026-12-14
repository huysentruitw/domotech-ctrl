#include "DimmerFilter.h"

#include <PinFactory.h>

#include <algorithm>

DimmerFilter::DimmerFilter(std::string_view id) noexcept
    : Filter(FilterType::Dimmer, id)
{
    m_inputPins = {
        PinFactory::CreateInputPin<DigitalValue>("Toggle", this)
    };

    m_outputPins = {
        PinFactory::CreateOutputPin<DimmerControlValue>("Control"),
        PinFactory::CreateOutputPin<DigitalValue>("Feedback")
    };
}

uint8_t DimmerFilter::GetLastOnPercentage() noexcept
{
    return m_lastOnPercentage;
}

void DimmerFilter::SetState(DimmerControlValue state) noexcept
{
    if (state.GetPercentage() > 0)
        m_lastOnPercentage = state.GetPercentage();

    ControlOutputPin()->SetState(state);
    FeedbackOutputPin()->SetState(DigitalValue(state.GetPercentage() > 0));
}

void DimmerFilter::Every100Ms() noexcept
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
    if (pin != ToggleInputPin())
        return;

    if (pin.GetStateAs<DigitalValue>() == DigitalValue(true))
        OnButtonPressed();
    else
        OnButtonReleased();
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
