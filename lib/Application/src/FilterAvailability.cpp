#include "FilterAvailability.h"

#include <algorithm>
#include <memory>
#include <set>
#include <vector>

namespace
{
    using PinSet = std::set<std::shared_ptr<Pin>>;

    PinSet GetPinsOfModulesNotAnswering(const ModuleCollection& modules) noexcept
    {
        PinSet pins;
        for (const auto& module : modules)
        {
            if (module->IsAnswering())
                continue;

            for (const auto direction : { PinDirection::Input, PinDirection::Output })
            {
                for (size_t i = 0; i < module->GetPinCount(direction); i++)
                    pins.insert(module->GetPin(direction, i).lock());
            }
        }

        return pins;
    }

    std::vector<std::weak_ptr<Pin>> GetControllingOrMeasuringPins(const Filter& filter) noexcept
    {
        switch (filter.GetType())
        {
            case FilterType::Switch:
            case FilterType::Light:
            case FilterType::Dimmer:
            case FilterType::Climate:
            case FilterType::HeatingSource:
                return { filter.GetPin(PinDirection::Output, 0) };
            case FilterType::Shutter:
                return { filter.GetPin(PinDirection::Output, 0), filter.GetPin(PinDirection::Output, 1) };
            case FilterType::DigitalPassthrough:
            case FilterType::TemperatureSensor:
                return { filter.GetPin(PinDirection::Input, 0) };
        }

        return {};
    }

    bool IsConnectedToAny(const std::weak_ptr<Pin>& filterPin, const PinSet& modulePins) noexcept
    {
        const auto connectedPins = filterPin.lock()->GetConnectedPins();
        return std::any_of(connectedPins.begin(), connectedPins.end(),
            [&](const auto& pin) { return modulePins.contains(pin.lock()); });
    }
}

AvailabilityByFilterId DetermineFilterAvailability(const FilterCollection& filters, const ModuleCollection& modules) noexcept
{
    const auto pinsNotAnswering = GetPinsOfModulesNotAnswering(modules);

    AvailabilityByFilterId availability;
    for (const auto& filter : filters)
    {
        const auto pins = GetControllingOrMeasuringPins(*filter);
        availability[filter->GetId()] = std::none_of(pins.begin(), pins.end(),
            [&](const auto& pin) { return IsConnectedToAny(pin, pinsNotAnswering); });
    }

    return availability;
}
