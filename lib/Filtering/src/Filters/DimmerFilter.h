#pragma once

#include <IPinObserver.h>

#include "Filter.h"
#include "IFilterStateStore.h"
#include "ILocalClock.h"

#include <cstdint>
#include <memory>
#include <vector>

class DimmerFilter final : public Filter, private IPinObserver
{
public:
    static constexpr int MinimumDimPercentage = 1;
    static constexpr int MaximumDimPercentage = 100;
    static constexpr int DimStepPercentage = 2;

    // A state is saved once it has not changed for this long, so dimming saves the final brightness and not every step
    static constexpr uint8_t SaveDelayIn100Ms = 5 * 10;

    DimmerFilter(std::string_view id = {}, IFilterStateStore* stateStore = nullptr, const ILocalClock* clock = nullptr) noexcept;

    uint8_t GetLastOnPercentage() noexcept;
    void SetState(DimmerControlValue state) noexcept;

    std::weak_ptr<Pin> GetToggleInputPin() const noexcept { return ToggleInputPin(); }
    std::weak_ptr<Pin> GetOnInputPin() const noexcept { return OnInputPin(); }
    std::weak_ptr<Pin> GetOffInputPin() const noexcept { return OffInputPin(); }
    std::weak_ptr<Pin> GetControlOutputPin() const noexcept { return ControlOutputPin(); }
    std::weak_ptr<Pin> GetFeedbackOutputPin() const noexcept { return FeedbackOutputPin(); }

private:
    enum class DimmingDirection { Up, Down };

    struct State
    {
        uint8_t LastOnPercentage = MaximumDimPercentage;
        bool OnTimerRunning = false;
        uint8_t CurrentPercentage = 0;

        bool operator==(const State&) const noexcept = default;
    };

    static constexpr uint8_t LongPressThresholdInHundredMs = 3;

    const std::shared_ptr<Pin>& ToggleInputPin() const noexcept { return m_inputPins[0]; }
    const std::shared_ptr<Pin>& OnInputPin() const noexcept { return m_inputPins[1]; }
    const std::shared_ptr<Pin>& OffInputPin() const noexcept { return m_inputPins[2]; }
    const std::shared_ptr<Pin>& ControlOutputPin() const noexcept { return m_outputPins[0]; }
    const std::shared_ptr<Pin>& FeedbackOutputPin() const noexcept { return m_outputPins[1]; }

    IFilterStateStore* const m_stateStore;
    const ILocalClock* const m_clock;
    uint8_t m_lastOnPercentage = MaximumDimPercentage;
    bool m_isPressed = false;
    bool m_isLongPress = false;
    uint8_t m_pressDurationInHundredMs = 0;
    DimmingDirection m_dimmingDirection = DimmingDirection::Down;
    uint32_t m_onTimeLeftIn100Ms = 0; // 0 when the timer is not running
    bool m_resumeOnTimer = false;
    State m_savedState;
    State m_previousState;
    uint8_t m_unchangedForIn100Ms = 0;

    void Every100Ms() noexcept override;
    void OnPinStateChanged(const Pin& pin) noexcept override;

    bool IsOnInputActive() const noexcept;
    void OnPulseOnOnInput() noexcept;
    void SwitchOnWithTimer() noexcept;
    void CountDownOnTimer() noexcept;
    void ResumeOnTimer() noexcept;
    void LoadState() noexcept;
    void SaveStateWhenSettled() noexcept;
    void HandleLongPress() noexcept;
    void SetOutputs(DimmerControlValue state) noexcept;
    void OnButtonPressed() noexcept;
    void OnButtonReleased() noexcept;
    void Toggle() noexcept;
    void StartDimming() noexcept;
    void DimOneStep() noexcept;
    DimmingDirection ChooseDimmingDirection(int percentage) const noexcept;
    int GetCurrentPercentage() const noexcept;
};
