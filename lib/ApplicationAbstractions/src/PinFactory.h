#pragma once

#include "IPinObserver.h"
#include "Pin.h"

#include <memory>

class PinFactory final
{
public:
    PinFactory() = delete; // Prevent instantiation of static class

    template<typename TState> static const std::shared_ptr<Pin> CreateInputPin(IPinObserver* observer = nullptr, const TState& defaultState = TState()) noexcept
    {
        return std::make_shared<Pin>(PinDirection::Input, defaultState, observer);
    }

    template<typename TState> static const std::shared_ptr<Pin> CreateInputPin(std::string_view name, IPinObserver* observer = nullptr, const TState& defaultState = TState()) noexcept
    {
        const auto pin = std::make_shared<Pin>(PinDirection::Input, defaultState, observer);
        pin->SetName(name);
        return pin;
    }

    // Can be connected to several outputs, such as the buttons that control the same light, and is on while any of them is on
    static const std::shared_ptr<Pin> CreateCombinedInputPin(std::string_view name, IPinObserver* observer = nullptr) noexcept
    {
        const auto pin = std::make_shared<Pin>(PinDirection::Input, DigitalValue(), observer, PinSources::Combined);
        pin->SetName(name);
        return pin;
    }

    template<typename TState> static const std::shared_ptr<Pin> CreateOutputPin(const TState& defaultState = TState()) noexcept
    {
        return std::make_shared<Pin>(PinDirection::Output, defaultState);
    }

    template<typename TState> static const std::shared_ptr<Pin> CreateOutputPin(std::string_view name, const TState& defaultState = TState()) noexcept
    {
        const auto pin = std::make_shared<Pin>(PinDirection::Output, defaultState);
        pin->SetName(name);
        return pin;
    }
};
