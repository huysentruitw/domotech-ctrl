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
}

void ShutterFilter::Open() noexcept
{
    m_currentShutterCommand = ShutterCommand::Open;

    // Never energize both directions: always release the opposite output first
    CloseOutputPin()->SetState(DigitalValue(false));

    // If the close relay still reports active, wait for its feedback to drop (see OnPinStateChanged)
    if (CloseFeedbackInputPin()->GetStateAs<DigitalValue>() == DigitalValue(false))
        OpenOutputPin()->SetState(DigitalValue(true));
}

void ShutterFilter::Close() noexcept
{
    m_currentShutterCommand = ShutterCommand::Close;

    // Never energize both directions: always release the opposite output first
    OpenOutputPin()->SetState(DigitalValue(false));

    // If the open relay still reports active, wait for its feedback to drop (see OnPinStateChanged)
    if (OpenFeedbackInputPin()->GetStateAs<DigitalValue>() == DigitalValue(false))
        CloseOutputPin()->SetState(DigitalValue(true));
}

void ShutterFilter::Stop() noexcept
{
    m_currentShutterCommand = ShutterCommand::Stop;
    OpenOutputPin()->SetState(DigitalValue(false));
    CloseOutputPin()->SetState(DigitalValue(false));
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
        if (pin.GetStateAs<DigitalValue>() == DigitalValue(false) && m_currentShutterCommand == ShutterCommand::Close)
            CloseOutputPin()->SetState(DigitalValue(true));
    }
    else if (pin == CloseFeedbackInputPin())
    {
        if (pin.GetStateAs<DigitalValue>() == DigitalValue(false) && m_currentShutterCommand == ShutterCommand::Open)
            OpenOutputPin()->SetState(DigitalValue(true));
    }
}
