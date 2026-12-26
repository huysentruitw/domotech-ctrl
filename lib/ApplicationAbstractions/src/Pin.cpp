#include "Pin.h"

namespace
{
    // Removes the given pin, and the pins that no longer exist
    void RemovePin(std::vector<std::weak_ptr<Pin>>& pins, const std::shared_ptr<Pin>& pinToRemove) noexcept
    {
        std::erase_if(pins, [&](const std::weak_ptr<Pin>& p) { return p.expired() || p.lock() == pinToRemove; });
    }

    void RemoveExpiredPins(std::vector<std::weak_ptr<Pin>>& pins) noexcept
    {
        RemovePin(pins, nullptr);
    }
}

Pin::Pin(const PinDirection direction, const PinState defaultState, IPinObserver* observer) noexcept
    : m_direction(direction)
    , m_defaultState(defaultState)
    , m_state(defaultState)
    , m_observer(observer)
{
}

Pin::~Pin()
{
    for (const auto& connectedPin : m_connectedPins)
    {
        if (const auto pin = connectedPin.lock())
        {
            RemoveExpiredPins(pin->m_connectedPins); // This pin has expired already
            if (m_direction == PinDirection::Output)
                pin->SetState(pin->GetStateFromOutputs());
        }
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
        NotifyConnectedInputPins();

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

    if (inputPinPtr->m_direction != PinDirection::Input || outputPinPtr->m_direction != PinDirection::Output)
        return false; // Invalid pin directions

    if (inputPinPtr->m_state.index() != outputPinPtr->m_state.index())
        return false; // State types do not match

    if (inputPinPtr->IsConnected() && !inputPinPtr->IsDigital())
        return false; // Input pin already connected to an output

    if (inputPinPtr->IsConnectedTo(outputPinPtr))
        return false; // Already connected to this output

    // Connect the pins
    inputPinPtr->m_connectedPins.push_back(outputPin);
    outputPinPtr->m_connectedPins.push_back(inputPin);

    inputPinPtr->SetState(inputPinPtr->GetStateFromOutputs());
    return true;
}

bool Pin::Disconnect(std::weak_ptr<Pin> inputPin, std::weak_ptr<Pin> outputPin) noexcept
{
    const auto inputPinPtr = inputPin.lock();
    const auto outputPinPtr = outputPin.lock();

    if (!inputPinPtr || !outputPinPtr)
        return false; // Invalid pins

    if (inputPinPtr->m_direction != PinDirection::Input || !inputPinPtr->IsConnectedTo(outputPinPtr))
        return false; // Not connected

    // Remove the connection
    RemovePin(inputPinPtr->m_connectedPins, outputPinPtr);
    RemovePin(outputPinPtr->m_connectedPins, inputPinPtr);

    inputPinPtr->SetState(inputPinPtr->GetStateFromOutputs());
    return true;
}

bool Pin::IsConnected() const noexcept
{
    return std::any_of(m_connectedPins.begin(), m_connectedPins.end(), [](const std::weak_ptr<Pin>& p) { return !p.expired(); });
}

bool Pin::IsConnectedTo(const std::shared_ptr<Pin>& other) const noexcept
{
    return std::any_of(m_connectedPins.begin(), m_connectedPins.end(), [&](const std::weak_ptr<Pin>& p) { return p.lock() == other; });
}

std::vector<std::weak_ptr<Pin>> Pin::GetConnectedPins() const noexcept
{
    std::vector<std::weak_ptr<Pin>> connectedPins;

    for (const auto& pin : m_connectedPins)
    {
        if (!pin.expired())
            connectedPins.push_back(pin);
    }

    return connectedPins;
}

void Pin::NotifyConnectedInputPins() noexcept
{
    // Index based: an observer may connect or destroy pins while we notify, which would invalidate iterators into m_connectedPins
    for (size_t i = 0; i < m_connectedPins.size();)
    {
        if (auto input = m_connectedPins[i].lock())
        {
            input->SetState(input->GetStateFromOutputs());
            ++i;
        }
        else
        {
            // Remove expired input pointers
            m_connectedPins.erase(m_connectedPins.begin() + i);
        }
    }
}

bool Pin::IsDigital() const noexcept
{
    return std::holds_alternative<DigitalValue>(m_state);
}

PinState Pin::GetStateFromOutputs() const noexcept
{
    PinState state = m_defaultState;

    for (const auto& connectedOutputPin : m_connectedPins)
    {
        const auto output = connectedOutputPin.lock();
        if (!output)
            continue;

        state = output->m_state;
        if (state == PinState(DigitalValue(true)))
            break; // A digital input is on while any of its outputs is on
    }

    return state;
}
