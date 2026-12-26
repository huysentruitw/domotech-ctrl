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
    for (const auto& connectedPin : m_connectedPins)
    {
        if (const auto pin = connectedPin.lock())
            pin->RemoveConnectedPin(nullptr); // This pin has expired already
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

void Pin::Resend() noexcept
{
    if (m_direction == PinDirection::Output)
        NotifyConnectedInputPins(true);
}

bool Pin::IsConfirmed() const noexcept
{
    if (m_direction == PinDirection::Input)
        return m_confirmed;

    return std::all_of(m_connectedPins.begin(), m_connectedPins.end(), [](const std::weak_ptr<Pin>& p)
    {
        const auto input = p.lock();
        return !input || input->m_confirmed;
    });
}

bool Pin::Connect(std::weak_ptr<Pin> inputPin, std::weak_ptr<Pin> outputPin) noexcept
{
    const auto inputPinPtr = inputPin.lock();
    const auto outputPinPtr = outputPin.lock();

    if (!inputPinPtr || !outputPinPtr)
        return false;

    if (inputPinPtr->m_direction != PinDirection::Input || outputPinPtr->m_direction != PinDirection::Output)
        return false;

    if (inputPinPtr->m_state.index() != outputPinPtr->m_state.index())
        return false;

    if (inputPinPtr->IsConnectedTo(outputPinPtr))
        return false;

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
        return false;

    if (inputPinPtr->m_direction != PinDirection::Input || outputPinPtr->m_direction != PinDirection::Output)
        return false;

    if (!inputPinPtr->IsConnectedTo(outputPinPtr))
        return false;

    // Input last: its observer must see both sides disconnected
    outputPinPtr->RemoveConnectedPin(inputPinPtr);
    inputPinPtr->RemoveConnectedPin(outputPinPtr);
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

void Pin::NotifyConnectedInputPins(bool alsoWhenUnchanged) noexcept
{
    // Index based: an observer may connect or destroy pins while we notify, which would invalidate iterators into m_connectedPins
    for (size_t i = 0; i < m_connectedPins.size();)
    {
        if (auto input = m_connectedPins[i].lock())
        {
            const bool changed = input->SetState(input->GetStateFromOutputs());
            if (!changed && alsoWhenUnchanged && input->m_observer)
                input->m_observer->OnPinStateChanged(*input);

            ++i;
        }
        else
        {
            m_connectedPins.erase(m_connectedPins.begin() + i);
        }
    }
}

void Pin::RemoveConnectedPin(const std::shared_ptr<Pin>& pinToRemove) noexcept
{
    std::erase_if(m_connectedPins, [&](const std::weak_ptr<Pin>& p) { return p.expired() || p.lock() == pinToRemove; });

    if (m_direction == PinDirection::Input)
        SetState(GetStateFromOutputs());
}

PinState Pin::GetStateFromOutputs() const noexcept
{
    std::shared_ptr<Pin> highest;
    for (const auto& connectedPin : m_connectedPins)
    {
        const auto output = connectedPin.lock();
        if (output && (!highest || output->m_state > highest->m_state))
            highest = output;
    }

    return highest ? highest->m_state : m_defaultState;
}
