#pragma once

#include <IPinObserver.h>

#include "Filter.h"

#include <memory>
#include <vector>

class DimmerFilter final : public Filter, private IPinObserver
{
public:
    static constexpr int MinimumDimPercentage = 1;
    static constexpr int MaximumDimPercentage = 100;
    static constexpr int DimStepPercentage = 2;

    DimmerFilter(std::string_view id = {}) noexcept;

    uint8_t GetLastOnPercentage() noexcept;
    void SetState(DimmerControlValue state) noexcept;

    std::weak_ptr<Pin> GetToggleInputPin() const noexcept { return ToggleInputPin(); }
    std::weak_ptr<Pin> GetControlOutputPin() const noexcept { return ControlOutputPin(); }
    std::weak_ptr<Pin> GetFeedbackOutputPin() const noexcept { return FeedbackOutputPin(); }

private:
    enum class DimmingDirection { Up, Down };

    static constexpr uint8_t LongPressThresholdInHundredMs = 3;

    const std::shared_ptr<Pin>& ToggleInputPin() const noexcept { return m_inputPins[0]; }
    const std::shared_ptr<Pin>& ControlOutputPin() const noexcept { return m_outputPins[0]; }
    const std::shared_ptr<Pin>& FeedbackOutputPin() const noexcept { return m_outputPins[1]; }

    uint8_t m_lastOnPercentage = 100;
    bool m_isPressed = false;
    bool m_isLongPress = false;
    uint8_t m_pressDurationInHundredMs = 0;
    DimmingDirection m_dimmingDirection = DimmingDirection::Down;

    void Every100Ms() noexcept override;
    void OnPinStateChanged(const Pin& pin) noexcept override;

    void OnButtonPressed() noexcept;
    void OnButtonReleased() noexcept;
    void Toggle() noexcept;
    void StartDimming() noexcept;
    void DimOneStep() noexcept;
    DimmingDirection ChooseDimmingDirection(int percentage) const noexcept;
    int GetCurrentPercentage() const noexcept;
};
