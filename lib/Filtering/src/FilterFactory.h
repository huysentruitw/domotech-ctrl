#pragma once

#include "Filter.h"
#include "FilterType.h"
#include "IFilterStateStore.h"
#include "ILocalClock.h"

#include <array>
#include <memory>
#include <string_view>

class FilterFactory final
{
public:
    FilterFactory() = delete; // Prevent instantiation of static class

    static constexpr std::array KnownFilterTypes
    {
        FilterType::Switch,
        FilterType::Light,
        FilterType::Dimmer,
        FilterType::Shutter,
        FilterType::Climate,
        FilterType::DigitalPassthrough,
        FilterType::HeatingSource,
        FilterType::TemperatureSensor,
        FilterType::Group,
    };

    static std::unique_ptr<Filter> TryCreateFilter(FilterType type, std::string_view id, IFilterStateStore* stateStore = nullptr, const ILocalClock* clock = nullptr) noexcept;
    static std::unique_ptr<Filter> TryCreateFilterByTypeName(std::string_view typeName, std::string_view id, IFilterStateStore* stateStore = nullptr, const ILocalClock* clock = nullptr) noexcept;
};
