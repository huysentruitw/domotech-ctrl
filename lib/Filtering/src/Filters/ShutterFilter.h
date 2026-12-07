#pragma once

#include <IPinObserver.h>

#include "Filter.h"

#include <memory>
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
    ShutterFilter(std::string_view id = {}) noexcept;

    void Open() noexcept;
    void Close() noexcept;
    void Stop() noexcept;

    std::weak_ptr<Pin> GetOpenInputPin() const noexcept { return OpenInputPin(); };
    std::weak_ptr<Pin> GetCloseInputPin() const noexcept { return CloseInputPin(); };
    std::weak_ptr<Pin> GetStopInputPin() const noexcept { return StopInputPin(); };
    std::weak_ptr<Pin> GetOpenFeedbackInputPin() const noexcept { return OpenFeedbackInputPin(); };
    std::weak_ptr<Pin> GetCloseFeedbackInputPin() const noexcept { return CloseFeedbackInputPin(); };
    std::weak_ptr<Pin> GetOpenOutputPin() const noexcept { return OpenOutputPin(); };
    std::weak_ptr<Pin> GetCloseOutputPin() const noexcept { return CloseOutputPin(); };

private:
    // Pins are owned by Node::m_inputPins / m_outputPins; these name them by index
    const std::shared_ptr<Pin>& OpenInputPin() const noexcept { return m_inputPins[0]; }
    const std::shared_ptr<Pin>& CloseInputPin() const noexcept { return m_inputPins[1]; }
    const std::shared_ptr<Pin>& StopInputPin() const noexcept { return m_inputPins[2]; }
    const std::shared_ptr<Pin>& OpenFeedbackInputPin() const noexcept { return m_inputPins[3]; }
    const std::shared_ptr<Pin>& CloseFeedbackInputPin() const noexcept { return m_inputPins[4]; }
    const std::shared_ptr<Pin>& OpenOutputPin() const noexcept { return m_outputPins[0]; }
    const std::shared_ptr<Pin>& CloseOutputPin() const noexcept { return m_outputPins[1]; }

    ShutterCommand m_currentShutterCommand = ShutterCommand::Stop;

    int64_t m_signalDurationInMs = -1;

    void Every100Ms() noexcept override;
    void OnPinStateChanged(const Pin& pin) noexcept override;
};
