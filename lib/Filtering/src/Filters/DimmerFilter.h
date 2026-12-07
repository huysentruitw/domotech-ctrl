#pragma once

#include <IPinObserver.h>

#include "Filter.h"

#include <memory>
#include <vector>

class DimmerFilter final : public Filter, private IPinObserver
{
public:
    DimmerFilter(std::string_view id = {}) noexcept;

    uint8_t GetLastOnPercentage() noexcept;
    void SetState(DimmerControlValue state) noexcept;

    std::weak_ptr<Pin> GetToggleInputPin() const noexcept { return ToggleInputPin(); }
    std::weak_ptr<Pin> GetControlOutputPin() const noexcept { return ControlOutputPin(); }
    std::weak_ptr<Pin> GetFeedbackOutputPin() const noexcept { return FeedbackOutputPin(); }

private:
    // Pins are owned by Node::m_inputPins / m_outputPins; these name them by index
    const std::shared_ptr<Pin>& ToggleInputPin() const noexcept { return m_inputPins[0]; }
    const std::shared_ptr<Pin>& ControlOutputPin() const noexcept { return m_outputPins[0]; }
    const std::shared_ptr<Pin>& FeedbackOutputPin() const noexcept { return m_outputPins[1]; }

    uint8_t m_lastOnPercentage = 100;
    bool m_isPressed = false;
    uint8_t m_pressDurationInHundredMs = 0;  // Tracks press duration in 100ms units
    bool m_isLongPress = false;                // True when press duration exceeds 300ms
    bool m_isDimming = false;                  // True when currently dimming
    int8_t m_dimmingDirection = 1;             // 1 for up, -1 for down

    void Every100Ms() noexcept override;
    void OnPinStateChanged(const Pin& pin) noexcept override;
    void HandleDimming() noexcept;
};
