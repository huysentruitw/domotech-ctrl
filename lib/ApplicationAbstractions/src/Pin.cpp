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

Pin::Pin(const PinDirection direction, const PinState defaultState, IPinObserver* observer, const PinSources sources) noexcept
    : m_direction(direction)
    , m_defaultState(defaultState)
    , m_state(defaultState)
    , m_observer(observer)
    , m_combinesSources(sources == PinSources::Combined && direction == PinDirection::Input && std::holds_alternative<DigitalValue>(defaultState))
{
}

Pin::~Pin()
{
    for (auto it = m_connectedInputPins.begin(); it != m_connectedInputPins.end(); ++it)
    {
        if (auto input = it->lock())
        {
            RemoveExpiredPins(input->m_connectedOutputPins); // This pin has expired already
            input->OnOutputPinRemoved();
        }
    }

    for (const auto& connectedOutputPin : m_connectedOutputPins)
    {
        if (auto output = connectedOutputPin.lock())
            RemoveExpiredPins(output->m_connectedInputPins);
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

bool Pin::CombinesSources() const noexcept
{
    return m_combinesSources;
}

bool Pin::Connect(std::weak_ptr<Pin> inputPin, std::weak_ptr<Pin> outputPin) noexcept
{
    const auto inputPinPtr = inputPin.lock();
    const auto outputPinPtr = outputPin.lock();

    if (!inputPinPtr || !outputPinPtr)
        return false; // Invalid pins

    auto& outputPins = inputPinPtr->m_connectedOutputPins;
    RemoveExpiredPins(outputPins);

    if (!outputPins.empty() && !inputPinPtr->m_combinesSources)
        return false; // Input pin already connected to an output

    if (std::any_of(outputPins.begin(), outputPins.end(), [&](const std::weak_ptr<Pin>& p) { return p.lock() == outputPinPtr; }))
        return false; // Already connected to this output

    if (inputPinPtr->m_direction != PinDirection::Input || outputPinPtr->m_direction != PinDirection::Output)
        return false; // Invalid pin directions

    if (inputPinPtr->m_state.index() != outputPinPtr->m_state.index())
        return false; // State types do not match

    // Connect the pins
    outputPins.push_back(outputPin);
    outputPinPtr->m_connectedInputPins.push_back(inputPin);

    // Initialize state from output pin
    inputPinPtr->SetState(inputPinPtr->m_combinesSources ? inputPinPtr->CombineSources() : outputPinPtr->m_state);
    return true;
}

bool Pin::Disconnect(std::weak_ptr<Pin> inputPin, std::weak_ptr<Pin> outputPin) noexcept
{
    const auto inputPinPtr = inputPin.lock();
    const auto outputPinPtr = outputPin.lock();

    if (!inputPinPtr || !outputPinPtr)
        return false; // Invalid pins

    const auto& outputPins = inputPinPtr->m_connectedOutputPins;
    if (std::none_of(outputPins.begin(), outputPins.end(), [&](const std::weak_ptr<Pin>& p) { return p.lock() == outputPinPtr; }))
        return false; // Not connected

    // Remove the connection
    RemovePin(inputPinPtr->m_connectedOutputPins, outputPinPtr);
    RemovePin(outputPinPtr->m_connectedInputPins, inputPinPtr);

    inputPinPtr->OnOutputPinRemoved();
    return true;
}

bool Pin::IsConnected() const noexcept
{
    const auto isAlive = [](const std::weak_ptr<Pin>& pin) { return !pin.expired(); };

    return std::any_of(m_connectedOutputPins.begin(), m_connectedOutputPins.end(), isAlive)
        || std::any_of(m_connectedInputPins.begin(), m_connectedInputPins.end(), isAlive);
}

std::vector<std::weak_ptr<Pin>> Pin::GetConnectedPins() const noexcept
{
    std::vector<std::weak_ptr<Pin>> connectedPins;

    for (const auto& pin : m_connectedOutputPins)
    {
        if (!pin.expired())
            connectedPins.push_back(pin);
    }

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
            input->SetState(input->m_combinesSources ? input->CombineSources() : newState);
            ++i;
        }
        else
        {
            // Remove expired input pointers
            m_connectedInputPins.erase(m_connectedInputPins.begin() + i);
        }
    }
}

void Pin::OnOutputPinRemoved() noexcept
{
    // The other sources of a combined input may still keep it on
    SetState(m_connectedOutputPins.empty() ? m_defaultState : CombineSources());
}

PinState Pin::CombineSources() const noexcept
{
    const bool isAnyOn = std::any_of(m_connectedOutputPins.begin(), m_connectedOutputPins.end(),
        [](const std::weak_ptr<Pin>& p)
        {
            const auto output = p.lock();
            return output && output->GetStateAs<DigitalValue>() == DigitalValue(true);
        });

    return DigitalValue(isAnyOn);
}
