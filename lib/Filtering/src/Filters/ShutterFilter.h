#pragma once

#include <IPinObserver.h>

#include "Filter.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

enum ShutterCommand
{
    Open,
    Close,
    Stop
};

class ShutterFilter final : public Filter, private IPinObserver
{
public:
    // How long an output stays on when the time the shutter needs is not set
    static constexpr uint32_t DefaultRunTimeIn100Ms = 2 * 60 * 10;

    // Rest between the two directions: reversing a motor that still turns damages it
    static constexpr uint8_t ReversePauseIn100Ms = 5;

    // The motor can still turn after a restart, in an unknown direction, until the module has released both outputs.
    // Longer than the pause above, as that takes a moment
    static constexpr uint8_t StartPauseIn100Ms = 10;

    ShutterFilter(std::string_view id = {}) noexcept;

    void Open() noexcept;
    void Close() noexcept;
    void Stop() noexcept;

    // Positions are percentages: 0 is closed, 100 is open
    bool SupportsPosition() const noexcept;
    std::optional<uint8_t> GetPosition() const noexcept; // Empty until the shutter went all the way once
    void SetPosition(uint8_t percentage) noexcept;

    std::weak_ptr<Pin> GetOpenInputPin() const noexcept { return OpenInputPin(); };
    std::weak_ptr<Pin> GetCloseInputPin() const noexcept { return CloseInputPin(); };
    std::weak_ptr<Pin> GetStopInputPin() const noexcept { return StopInputPin(); };
    std::weak_ptr<Pin> GetOpenFeedbackInputPin() const noexcept { return OpenFeedbackInputPin(); };
    std::weak_ptr<Pin> GetCloseFeedbackInputPin() const noexcept { return CloseFeedbackInputPin(); };
    std::weak_ptr<Pin> GetOpenOutputPin() const noexcept { return OpenOutputPin(); };
    std::weak_ptr<Pin> GetCloseOutputPin() const noexcept { return CloseOutputPin(); };

private:
    const std::shared_ptr<Pin>& OpenInputPin() const noexcept { return m_inputPins[0]; }
    const std::shared_ptr<Pin>& CloseInputPin() const noexcept { return m_inputPins[1]; }
    const std::shared_ptr<Pin>& StopInputPin() const noexcept { return m_inputPins[2]; }
    const std::shared_ptr<Pin>& OpenFeedbackInputPin() const noexcept { return m_inputPins[3]; }
    const std::shared_ptr<Pin>& CloseFeedbackInputPin() const noexcept { return m_inputPins[4]; }
    const std::shared_ptr<Pin>& OpenOutputPin() const noexcept { return m_outputPins[0]; }
    const std::shared_ptr<Pin>& CloseOutputPin() const noexcept { return m_outputPins[1]; }

    ShutterCommand m_currentShutterCommand = ShutterCommand::Stop;

    int64_t m_signalDurationInMs = -1;

    uint32_t m_runTimeLeftIn100Ms = 0;

    ShutterCommand m_lastDirection = ShutterCommand::Stop;
    uint8_t m_reversePauseLeftIn100Ms = StartPauseIn100Ms;

    std::optional<float> m_position;
    std::optional<uint8_t> m_targetPosition;

    void Every100Ms() noexcept override;
    void OnPinStateChanged(const Pin& pin) noexcept override;

    void Run(ShutterCommand direction) noexcept;
    void SwitchOnWhenAllowed() noexcept;
    void SwitchOff(ShutterCommand direction) noexcept;
    void StartReversePause(ShutterCommand direction) noexcept;
    void RunTowardsTarget() noexcept;
    void TrackMovement() noexcept;
    bool IsTargetReached() const noexcept;

    uint32_t GetTravelTimeIn100Ms(ShutterCommand direction) const noexcept;
    const std::shared_ptr<Pin>& OutputPin(ShutterCommand direction) const noexcept;
    const std::shared_ptr<Pin>& FeedbackInputPin(ShutterCommand direction) const noexcept;
};
