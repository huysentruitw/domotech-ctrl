#pragma once

#include <IPinObserver.h>

#include "Filter.h"

#include <cstdint>
#include <memory>
#include <vector>

class SwitchFilter final : public Filter, private IPinObserver
{
public:
    SwitchFilter(std::string_view id = {}) noexcept;

    void SetState(DigitalValue state) noexcept;
    void Every100Ms() noexcept override;

    std::weak_ptr<Pin> GetToggleInputPin() const noexcept { return ToggleInputPin(); };
    std::weak_ptr<Pin> GetFeedbackInputPin() const noexcept { return FeedbackInputPin(); };
    std::weak_ptr<Pin> GetOnInputPin() const noexcept { return OnInputPin(); };
    std::weak_ptr<Pin> GetOffInputPin() const noexcept { return OffInputPin(); };
    std::weak_ptr<Pin> GetControlOutputPin() const noexcept { return ControlOutputPin(); };
    std::weak_ptr<Pin> GetFeedbackOutputPin() const noexcept { return FeedbackOutputPin(); };

private:
    const std::shared_ptr<Pin>& ToggleInputPin() const noexcept { return m_inputPins[0]; }
    const std::shared_ptr<Pin>& FeedbackInputPin() const noexcept { return m_inputPins[1]; }
    const std::shared_ptr<Pin>& OnInputPin() const noexcept { return m_inputPins[2]; }
    const std::shared_ptr<Pin>& OffInputPin() const noexcept { return m_inputPins[3]; }
    const std::shared_ptr<Pin>& ControlOutputPin() const noexcept { return m_outputPins[0]; }
    const std::shared_ptr<Pin>& FeedbackOutputPin() const noexcept { return m_outputPins[1]; }

    uint32_t m_onTimeLeftIn100Ms = 0; // 0 when the timer is not running

    void OnPinStateChanged(const Pin& pin) noexcept override;
    void OnPulseOnOnInput() noexcept;
};
