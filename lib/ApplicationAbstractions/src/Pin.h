#pragma once

#include "DigitalValue.h"
#include "DimmerControlValue.h"
#include "IPinObserver.h"
#include "TemperatureValue.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <string>
#include <variant>
#include <vector>

enum class PinDirection
{
    Input,
    Output
};

typedef std::variant<
    DigitalValue,
    DimmerControlValue,
    TemperatureValue> PinState;

constexpr const char* PinStateTypes[] = {
    "DigitalValue",
    "DimmerControlValue",
    "TemperatureValue"
};

class Pin final
{
public:
    Pin(const PinDirection direction, const PinState defaultState, IPinObserver* observer = nullptr) noexcept;

    ~Pin() noexcept;

    std::string_view GetName() const noexcept;
    void SetName(std::string_view name) noexcept;

    PinDirection GetDirection() const noexcept;
    const PinState& GetState() const noexcept;
    template<typename TState> TState GetStateAs() const noexcept
    {
        auto state = std::get_if<TState>(&m_state);
        return state ? *state : TState{};
    }

    bool SetState(const PinState& newState) noexcept;

    // A digital input can be connected to several outputs, and is on while any of them is on. Other inputs take one output.
    static bool Connect(std::weak_ptr<Pin> inputPin, std::weak_ptr<Pin> outputPin) noexcept;
    static bool Disconnect(std::weak_ptr<Pin> inputPin, std::weak_ptr<Pin> outputPin) noexcept;
    bool IsConnected() const noexcept;

    std::vector<std::weak_ptr<Pin>> GetConnectedPins() const noexcept;

    bool operator==(const std::shared_ptr<Pin>& other) const noexcept
    {
        return this == other.get();
    }

private:
    const PinDirection m_direction;
    const PinState m_defaultState;
    PinState m_state;
    IPinObserver* m_observer = nullptr;

    std::string m_name; // Owned: module pin names are given by the user, not literals

    std::vector<std::weak_ptr<Pin>> m_connectedPins; // Outputs for an input pin, inputs for an output pin

    void NotifyConnectedInputPins() noexcept;
    bool IsConnectedTo(const std::shared_ptr<Pin>& other) const noexcept;
    bool IsDigital() const noexcept;
    PinState GetStateFromOutputs() const noexcept;
};

template<typename TContainer>
int8_t FindIndex(const Pin& pin, const TContainer& list) noexcept
{
    for (uint8_t i = 0; i < list.size(); ++i)
        if (pin == list[i])
            return i;

    return -1;
}
