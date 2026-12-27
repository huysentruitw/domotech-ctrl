#pragma once

#include <IPinObserver.h>

#include "Filter.h"
#include "IFilterStateStore.h"
#include "ILocalClock.h"

#include <cstdint>
#include <memory>
#include <vector>

class LightFilter final : public Filter, private IPinObserver
{
public:
    // A state is saved once it has not changed for this long, to spare the flash
    static constexpr uint8_t SaveDelayIn100Ms = 5 * 10;

    LightFilter(std::string_view id = {}, IFilterStateStore* stateStore = nullptr, const ILocalClock* clock = nullptr) noexcept;

    void SetState(DigitalValue state) noexcept;
    void Every100Ms() noexcept override;

    std::weak_ptr<Pin> GetToggleInputPin() const noexcept { return ToggleInputPin(); }
    std::weak_ptr<Pin> GetFeedbackInputPin() const noexcept { return FeedbackInputPin(); }
    std::weak_ptr<Pin> GetOnInputPin() const noexcept { return OnInputPin(); }
    std::weak_ptr<Pin> GetOffInputPin() const noexcept { return OffInputPin(); }
    std::weak_ptr<Pin> GetControlOutputPin() const noexcept { return ControlOutputPin(); }
    std::weak_ptr<Pin> GetFeedbackOutputPin() const noexcept { return FeedbackOutputPin(); }

private:
    const std::shared_ptr<Pin>& ToggleInputPin() const noexcept { return m_inputPins[0]; }
    const std::shared_ptr<Pin>& FeedbackInputPin() const noexcept { return m_inputPins[1]; }
    const std::shared_ptr<Pin>& OnInputPin() const noexcept { return m_inputPins[2]; }
    const std::shared_ptr<Pin>& OffInputPin() const noexcept { return m_inputPins[3]; }
    const std::shared_ptr<Pin>& ControlOutputPin() const noexcept { return m_outputPins[0]; }
    const std::shared_ptr<Pin>& FeedbackOutputPin() const noexcept { return m_outputPins[1]; }

    IFilterStateStore* const m_stateStore;
    const ILocalClock* const m_clock;
    uint32_t m_onTimeLeftIn100Ms = 0; // 0 when the timer is not running
    bool m_resumeOnTimer = false;
    bool m_savedOnTimerRunning = false;
    uint8_t m_unsavedForIn100Ms = 0;

    void OnPinStateChanged(const Pin& pin) noexcept override;
    bool IsOnInputActive() const noexcept;
    void OnPulseOnOnInput() noexcept;
    void CountDownOnTimer() noexcept;
    void ResumeOnTimer() noexcept;
    void LoadState() noexcept;
    void SaveStateWhenSettled() noexcept;
};
