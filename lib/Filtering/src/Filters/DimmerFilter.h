#pragma once

#include <IPinObserver.h>

#include "Filter.h"

#include <cstdint>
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
    std::weak_ptr<Pin> GetOnInputPin() const noexcept { return OnInputPin(); }
    std::weak_ptr<Pin> GetOffInputPin() const noexcept { return OffInputPin(); }
    std::weak_ptr<Pin> GetControlOutputPin() const noexcept { return ControlOutputPin(); }
    std::weak_ptr<Pin> GetFeedbackOutputPin() const noexcept { return FeedbackOutputPin(); }

private:
    enum class DimmingDirection { Up, Down };

    static constexpr uint8_t LongPressThresholdInHundredMs = 3;

    const std::shared_ptr<Pin>& ToggleInputPin() const noexcept { return m_inputPins[0]; }
    const std::shared_ptr<Pin>& OnInputPin() const noexcept { return m_inputPins[1]; }
    const std::shared_ptr<Pin>& OffInputPin() const noexcept { return m_inputPins[2]; }
    const std::shared_ptr<Pin>& ControlOutputPin() const noexcept { return m_outputPins[0]; }
    const std::shared_ptr<Pin>& FeedbackOutputPin() const noexcept { return m_outputPins[1]; }

    uint8_t m_lastOnPercentage = 100;
    bool m_isPressed = false;
    bool m_isLongPress = false;
    uint8_t m_pressDurationInHundredMs = 0;
    DimmingDirection m_dimmingDirection = DimmingDirection::Down;
    uint32_t m_onTimeLeftIn100Ms = 0; // 0 when the timer is not running

    void Every100Ms() noexcept override;
    void OnPinStateChanged(const Pin& pin) noexcept override;

    void OnPulseOnOnInput() noexcept;
    void CountDownOnTimer() noexcept;
    void SetOutputs(DimmerControlValue state) noexcept;
    void OnButtonPressed() noexcept;
    void OnButtonReleased() noexcept;
    void Toggle() noexcept;
    void StartDimming() noexcept;
    void DimOneStep() noexcept;
    DimmingDirection ChooseDimmingDirection(int percentage) const noexcept;
    int GetCurrentPercentage() const noexcept;
};
