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

enum class PinSources
{
    Single,
    Combined // For digital inputs: on while any of the connected outputs is on
};

class Pin final
{
public:
    Pin(const PinDirection direction, const PinState defaultState, IPinObserver* observer = nullptr, const PinSources sources = PinSources::Single) noexcept;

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

    // Whether this input can be connected to more than one output
    bool CombinesSources() const noexcept;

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
    const bool m_combinesSources;

    std::string m_name; // Owned: module pin names are given by the user, not literals

    std::vector<std::weak_ptr<Pin>> m_connectedOutputPins; // At most one, unless m_combinesSources
    std::vector<std::weak_ptr<Pin>> m_connectedInputPins;

    void NotifyConnectedInputPins(const PinState& newState) noexcept;
    void OnOutputPinRemoved() noexcept;
    PinState CombineSources() const noexcept;
};

template<typename TContainer>
int8_t FindIndex(const Pin& pin, const TContainer& list) noexcept
{
    for (uint8_t i = 0; i < list.size(); ++i)
        if (pin == list[i])
            return i;

    return -1;
}
