#pragma once

#include <IPinObserver.h>

#include "Filter.h"

#include <memory>
#include <vector>

class SwitchFilter final : public Filter, private IPinObserver
{
public:
    SwitchFilter(std::string_view id = {}) noexcept;

    void SetState(DigitalValue state) noexcept;

    std::weak_ptr<Pin> GetToggleInputPin() const noexcept { return ToggleInputPin(); };
    std::weak_ptr<Pin> GetFeedbackInputPin() const noexcept { return FeedbackInputPin(); };
    std::weak_ptr<Pin> GetControlOutputPin() const noexcept { return ControlOutputPin(); };
    std::weak_ptr<Pin> GetFeedbackOutputPin() const noexcept { return FeedbackOutputPin(); };

private:
    // Pins are owned by Node::m_inputPins / m_outputPins; these name them by index
    const std::shared_ptr<Pin>& ToggleInputPin() const noexcept { return m_inputPins[0]; }
    const std::shared_ptr<Pin>& FeedbackInputPin() const noexcept { return m_inputPins[1]; }
    const std::shared_ptr<Pin>& ControlOutputPin() const noexcept { return m_outputPins[0]; }
    const std::shared_ptr<Pin>& FeedbackOutputPin() const noexcept { return m_outputPins[1]; }

    void OnPinStateChanged(const Pin& pin) noexcept override;
};
