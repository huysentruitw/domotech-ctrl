#include "ShutterFilter.h"

#include <PinFactory.h>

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
}

void ShutterFilter::Every100Ms() noexcept
{
    if (m_signalDurationInMs >= 0 && m_signalDurationInMs < 10000)
        m_signalDurationInMs += 100;

    EnergizeWhenOppositeIsReleased();
}

void ShutterFilter::Open() noexcept
{
    m_currentShutterCommand = ShutterCommand::Open;

    // Never energize both directions: always release the opposite output first
    CloseOutputPin()->SetState(DigitalValue(false));
    EnergizeWhenOppositeIsReleased();
}

void ShutterFilter::Close() noexcept
{
    m_currentShutterCommand = ShutterCommand::Close;

    // Never energize both directions: always release the opposite output first
    OpenOutputPin()->SetState(DigitalValue(false));
    EnergizeWhenOppositeIsReleased();
}

void ShutterFilter::Stop() noexcept
{
    m_currentShutterCommand = ShutterCommand::Stop;
    OpenOutputPin()->SetState(DigitalValue(false));
    CloseOutputPin()->SetState(DigitalValue(false));
}

void ShutterFilter::EnergizeWhenOppositeIsReleased() noexcept
{
    if (m_currentShutterCommand == ShutterCommand::Stop)
        return;

    const bool opening = m_currentShutterCommand == ShutterCommand::Open;
    const auto& output = opening ? OpenOutputPin() : CloseOutputPin();
    const auto& oppositeOutput = opening ? CloseOutputPin() : OpenOutputPin();
    const auto& oppositeFeedback = opening ? CloseFeedbackInputPin() : OpenFeedbackInputPin();

    if (output->GetStateAs<DigitalValue>())
        return;

    // The release of the opposite relay may have been lost on the bus, or its feedback may still have to drop.
    // Checked again when the feedback changes and every 100 ms.
    if (oppositeOutput->AreConnectedInputPinsConfirmed() && !oppositeFeedback->GetStateAs<DigitalValue>())
        output->SetState(DigitalValue(true));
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
    else if (pin == OpenFeedbackInputPin() || pin == CloseFeedbackInputPin())
    {
        EnergizeWhenOppositeIsReleased();
    }
}
