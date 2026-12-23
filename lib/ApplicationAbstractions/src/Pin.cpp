#include "Pin.h"

Pin::Pin(const PinDirection direction, const PinState defaultState, IPinObserver* observer) noexcept
    : m_direction(direction)
    , m_defaultState(defaultState)
    , m_state(defaultState)
    , m_observer(observer)
{
}

Pin::~Pin()
{
    for (auto it = m_connectedInputPins.begin(); it != m_connectedInputPins.end(); ++it)
    {
        if (auto input = it->lock())
        {
            input->m_connectedOutputPin.reset(); // Clear the connection
            input->SetState(input->m_defaultState);
        }
    }

    if (auto output = m_connectedOutputPin.lock())
    {
        auto& inputs = output->m_connectedInputPins;
        inputs.erase(
            std::remove_if(inputs.begin(), inputs.end(), [](const std::weak_ptr<Pin>& p) { return p.expired(); }),
            inputs.end());
    }
}

std::string_view Pin::GetName() const noexcept
{
    return m_name;
}

void Pin::SetName(std::string_view name) noexcept
{
    m_name = name;
}

PinDirection Pin::GetDirection() const noexcept
{
    return m_direction;
}

const PinState& Pin::GetState() const noexcept
{
    return m_state;
}

bool Pin::SetState(const PinState& newState) noexcept
{
    if (newState == m_state)
        return false;

    m_state = newState;

    if (m_direction == PinDirection::Output)
        NotifyConnectedInputPins(newState);

    if (m_observer)
        m_observer->OnPinStateChanged(*this);

    return true;
}

bool Pin::Connect(std::weak_ptr<Pin> inputPin, std::weak_ptr<Pin> outputPin) noexcept
{
    const auto inputPinPtr = inputPin.lock();
    const auto outputPinPtr = outputPin.lock();

    if (!inputPinPtr || !outputPinPtr)
        return false; // Invalid pins

    if (!inputPinPtr->m_connectedOutputPin.expired())
        return false; // Input pin already connected to an output

    if (inputPinPtr->m_direction != PinDirection::Input || outputPinPtr->m_direction != PinDirection::Output)
        return false; // Invalid pin directions

    if (inputPinPtr->m_state.index() != outputPinPtr->m_state.index())
        return false; // State types do not match

    // Connect the pins
    inputPinPtr->m_connectedOutputPin = outputPin;
    outputPinPtr->m_connectedInputPins.push_back(inputPin);

    // Initialize state from output pin
    inputPinPtr->SetState(outputPinPtr->m_state);
    return true;
}

bool Pin::Disconnect(std::weak_ptr<Pin> inputPin, std::weak_ptr<Pin> outputPin) noexcept
{
    const auto inputPinPtr = inputPin.lock();
    const auto outputPinPtr = outputPin.lock();

    if (!inputPinPtr || !outputPinPtr)
        return false; // Invalid pins

    if (inputPinPtr->m_connectedOutputPin.lock() != outputPinPtr)
        return false; // Not connected

    // Remove the connection
    inputPinPtr->m_connectedOutputPin.reset();
    outputPinPtr->m_connectedInputPins.erase(
        std::remove_if(
            outputPinPtr->m_connectedInputPins.begin(),
            outputPinPtr->m_connectedInputPins.end(),
            [inputPinPtr](const std::weak_ptr<Pin>& p)
            {
                return p.lock() == inputPinPtr;
            }),
        outputPinPtr->m_connectedInputPins.end());

    // Reset state on disconnected
    inputPinPtr->SetState(inputPinPtr->m_defaultState);
    return true;
}

bool Pin::IsConnected() const noexcept
{
    if (!m_connectedOutputPin.expired())
        return true;

    for (const auto& pin : m_connectedInputPins)
    {
        if (!pin.expired())
            return true;
    }

    return false;
}

bool Pin::IsConfirmed() const noexcept
{
    return m_isConfirmed;
}

void Pin::SetConfirmed(bool confirmed) noexcept
{
    m_isConfirmed = confirmed;
}

bool Pin::AreConnectedInputPinsConfirmed() const noexcept
{
    for (const auto& pin : m_connectedInputPins)
    {
        const auto input = pin.lock();
        if (input && !input->m_isConfirmed)
            return false;
    }

    return true;
}

std::vector<std::weak_ptr<Pin>> Pin::GetConnectedPins() const noexcept
{
    std::vector<std::weak_ptr<Pin>> connectedPins;

    if (!m_connectedOutputPin.expired())
        connectedPins.push_back(m_connectedOutputPin);

    for (const auto& pin : m_connectedInputPins)
    {
        if (!pin.expired())
            connectedPins.push_back(pin);
    }

    return connectedPins;
}

void Pin::NotifyConnectedInputPins(const PinState& newState) noexcept
{
    // Index based: an observer may connect or destroy pins while we notify, which would invalidate iterators into m_connectedInputPins
    for (size_t i = 0; i < m_connectedInputPins.size();)
    {
        if (auto input = m_connectedInputPins[i].lock())
        {
            input->SetState(newState);
            ++i;
        }
        else
        {
            // Remove expired input pointers
            m_connectedInputPins.erase(m_connectedInputPins.begin() + i);
        }
    }
}
