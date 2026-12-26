#include "ShutterFilter.h"

#include <PinFactory.h>

#include <algorithm>
#include <cmath>

namespace
{
    constexpr SettingDescriptor Settings[] =
    {
        // How long the shutter needs to go all the way; 0 when not known. Both together make it possible to set a position
        { .Name = "OpenTime", .Unit = SettingUnit::Seconds, .Default = 0.0f, .Min = 0.0f, .Max = 600.0f, .Step = 0.5f },
        { .Name = "CloseTime", .Unit = SettingUnit::Seconds, .Default = 0.0f, .Min = 0.0f, .Max = 600.0f, .Step = 0.5f },
    };

    constexpr size_t OpenTimeSetting = 0;
    constexpr size_t CloseTimeSetting = 1;

    constexpr ShutterCommand Opposite(ShutterCommand direction) noexcept
    {
        return direction == ShutterCommand::Open ? ShutterCommand::Close : ShutterCommand::Open;
    }
}

ShutterFilter::ShutterFilter(std::string_view id) noexcept
    : Filter(FilterType::Shutter, id)
{
    m_inputPins = {
        PinFactory::CreateInputPin<DigitalValue>("Open", this),
        PinFactory::CreateInputPin<DigitalValue>("Close", this),
        PinFactory::CreateInputPin<DigitalValue>("Stop", this),
        PinFactory::CreateInputPin<DigitalValue>("OpenFeedback", this),
        PinFactory::CreateInputPin<DigitalValue>("CloseFeedback", this)
    };

    m_outputPins = {
        PinFactory::CreateOutputPin<DigitalValue>("Open"),
        PinFactory::CreateOutputPin<DigitalValue>("Close")
    };

    DefineSettings(Settings);
}

void ShutterFilter::Every100Ms() noexcept
{
    if (m_signalDurationInMs >= 0 && m_signalDurationInMs < 10000)
        m_signalDurationInMs += 100;

    if (m_reversePauseLeftIn100Ms > 0)
        m_reversePauseLeftIn100Ms--;

    ReleaseOnceAfterStart();

    if (m_currentShutterCommand == ShutterCommand::Stop)
        return;

    if (OutputPin(m_currentShutterCommand)->GetStateAs<DigitalValue>())
        TrackMovement();
    else
        SwitchOnWhenAllowed();
}

void ShutterFilter::Open() noexcept
{
    m_targetPosition.reset();
    Run(ShutterCommand::Open);
}

void ShutterFilter::Close() noexcept
{
    m_targetPosition.reset();
    Run(ShutterCommand::Close);
}

void ShutterFilter::Stop() noexcept
{
    m_targetPosition.reset();
    m_currentShutterCommand = ShutterCommand::Stop;
    SwitchOff(ShutterCommand::Open);
    SwitchOff(ShutterCommand::Close);
}

bool ShutterFilter::SupportsPosition() const noexcept
{
    return GetSetting(OpenTimeSetting) > 0 && GetSetting(CloseTimeSetting) > 0;
}

std::optional<uint8_t> ShutterFilter::GetPosition() const noexcept
{
    if (!m_position)
        return std::nullopt;

    return static_cast<uint8_t>(std::lround(*m_position));
}

void ShutterFilter::SetPosition(uint8_t percentage) noexcept
{
    // All the way does not depend on where the shutter is, and corrects a position that has drifted
    if (percentage >= 100)
        return Open();

    if (percentage == 0)
        return Close();

    if (!SupportsPosition())
        return;

    m_targetPosition = percentage;
    RunTowardsTarget();
}

void ShutterFilter::RunTowardsTarget() noexcept
{
    // Without a known position, first go all the way to the nearest end
    if (!m_position)
        Run(*m_targetPosition >= 50 ? ShutterCommand::Open : ShutterCommand::Close);
    else if (std::fabs(*m_position - *m_targetPosition) < 1.0f)
        Stop();
    else
        Run(*m_position < *m_targetPosition ? ShutterCommand::Open : ShutterCommand::Close);
}

void ShutterFilter::Run(ShutterCommand direction) noexcept
{
    m_currentShutterCommand = direction;

    // A bit longer than the shutter needs, so it certainly reaches the end; its limit switch stops the motor there
    const uint32_t travelTime = GetTravelTimeIn100Ms(direction);
    m_runTimeLeftIn100Ms = travelTime > 0 ? travelTime + travelTime / 10 + 1 : DefaultRunTimeIn100Ms;

    ReleaseOnceAfterStart();

    // Never energize both directions: always release the opposite output first
    SwitchOff(Opposite(direction));
    SwitchOnWhenAllowed();
}

void ShutterFilter::ReleaseOnceAfterStart() noexcept
{
    if (m_releasedAfterStart)
        return;

    m_releasedAfterStart = true;

    // The relays keep their state while the controller restarts, so the motor can still run, without a time limit
    SwitchOff(ShutterCommand::Open);
    SwitchOff(ShutterCommand::Close);

    // It is not known in which direction, so this pause goes for both
    StartReversePause(ShutterCommand::Stop);
}

void ShutterFilter::SwitchOnWhenAllowed() noexcept
{
    const auto direction = m_currentShutterCommand;

    // If the opposite relay still reports active, wait for its feedback to drop
    if (FeedbackInputPin(Opposite(direction))->GetStateAs<DigitalValue>())
        return;

    // Without feedback, at least the module must have got the command; the motor's rest starts then
    if (!OutputPin(Opposite(direction))->IsConfirmed())
    {
        StartReversePause(Opposite(direction));
        return;
    }

    if (m_reversePauseLeftIn100Ms > 0 && m_lastDirection != direction)
        return;

    OutputPin(direction)->SetState(DigitalValue(true));
}

void ShutterFilter::SwitchOff(ShutterCommand direction) noexcept
{
    if (OutputPin(direction)->SetState(DigitalValue(false)))
        StartReversePause(direction);
    else
        OutputPin(direction)->Resend(); // The relay can be on without the controller knowing
}

void ShutterFilter::StartReversePause(ShutterCommand direction) noexcept
{
    m_lastDirection = direction;
    m_reversePauseLeftIn100Ms = ReversePauseIn100Ms;
}

void ShutterFilter::TrackMovement() noexcept
{
    const bool opening = m_currentShutterCommand == ShutterCommand::Open;

    if (m_position && SupportsPosition())
    {
        const float step = 100.0f / GetTravelTimeIn100Ms(m_currentShutterCommand);
        m_position = std::clamp(*m_position + (opening ? step : -step), 0.0f, 100.0f);

        if (IsTargetReached())
        {
            Stop();
            return;
        }
    }

    if (--m_runTimeLeftIn100Ms > 0)
        return;

    if (SupportsPosition())
        m_position = opening ? 100.0f : 0.0f;

    if (m_targetPosition)
        RunTowardsTarget();
    else
        Stop();
}

bool ShutterFilter::IsTargetReached() const noexcept
{
    if (!m_targetPosition)
        return false;

    constexpr float Epsilon = 0.01f;
    return m_currentShutterCommand == ShutterCommand::Open
        ? *m_position >= *m_targetPosition - Epsilon
        : *m_position <= *m_targetPosition + Epsilon;
}

uint32_t ShutterFilter::GetTravelTimeIn100Ms(ShutterCommand direction) const noexcept
{
    return static_cast<uint32_t>(GetSetting(direction == ShutterCommand::Open ? OpenTimeSetting : CloseTimeSetting) * 10);
}

const std::shared_ptr<Pin>& ShutterFilter::OutputPin(ShutterCommand direction) const noexcept
{
    return direction == ShutterCommand::Open ? OpenOutputPin() : CloseOutputPin();
}

const std::shared_ptr<Pin>& ShutterFilter::FeedbackInputPin(ShutterCommand direction) const noexcept
{
    return direction == ShutterCommand::Open ? OpenFeedbackInputPin() : CloseFeedbackInputPin();
}

void ShutterFilter::OnPinStateChanged(const Pin& pin) noexcept
{
    if (pin == OpenInputPin())
    {
        if (pin.GetStateAs<DigitalValue>() == DigitalValue(true))
        {
            Open();
            m_signalDurationInMs = 0;
        }
        else
        {
            if (m_currentShutterCommand == ShutterCommand::Open && m_signalDurationInMs >= 1000)
            {
                // Stop the shutter when released after long press
                Stop();
            }

            m_signalDurationInMs = -1;
        }
    }
    else if (pin == CloseInputPin())
    {
        if (pin.GetStateAs<DigitalValue>() == DigitalValue(true))
        {
            Close();
            m_signalDurationInMs = 0;
        }
        else
        {
            if (m_currentShutterCommand == ShutterCommand::Close && m_signalDurationInMs >= 1000)
            {
                // Stop the shutter when released after long press
                Stop();
            }

            m_signalDurationInMs = -1;
        }
    }
    else if (pin == StopInputPin())
    {
        if (pin.GetStateAs<DigitalValue>() == DigitalValue(true))
        {
            Stop();

            m_signalDurationInMs = -1;
        }
    }
    else if (pin == OpenFeedbackInputPin())
    {
        // The relay has only released now, so the motor's rest starts here
        if (pin.GetStateAs<DigitalValue>() == DigitalValue(false))
            StartReversePause(ShutterCommand::Open);
    }
    else if (pin == CloseFeedbackInputPin())
    {
        if (pin.GetStateAs<DigitalValue>() == DigitalValue(false))
            StartReversePause(ShutterCommand::Close);
    }
}
