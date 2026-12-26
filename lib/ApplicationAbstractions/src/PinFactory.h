#pragma once

#include "IPinObserver.h"
#include "Pin.h"

#include <memory>

class PinFactory final
{
public:
    PinFactory() = delete; // Prevent instantiation of static class

    template<typename TState> static const std::shared_ptr<Pin> CreateInputPin(IPinObserver* observer = nullptr, const TState& initialState = TState()) noexcept
    {
        return std::make_shared<Pin>(PinDirection::Input, initialState, observer);
    }

    template<typename TState> static const std::shared_ptr<Pin> CreateInputPin(std::string_view name, IPinObserver* observer = nullptr, const TState& initialState = TState()) noexcept
    {
        const auto pin = std::make_shared<Pin>(PinDirection::Input, initialState, observer);
        pin->SetName(name);
        return pin;
    }

    template<typename TState> static const std::shared_ptr<Pin> CreateOutputPin(const TState& initialState = TState()) noexcept
    {
        return std::make_shared<Pin>(PinDirection::Output, initialState);
    }

    template<typename TState> static const std::shared_ptr<Pin> CreateOutputPin(std::string_view name, const TState& initialState = TState()) noexcept
    {
        const auto pin = std::make_shared<Pin>(PinDirection::Output, initialState);
        pin->SetName(name);
        return pin;
    }
};
