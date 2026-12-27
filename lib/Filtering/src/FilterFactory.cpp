#include "FilterFactory.h"

#include "Filters/ClimateFilter.h"
#include "Filters/DigitalPassthroughFilter.h"
#include "Filters/DimmerFilter.h"
#include "Filters/GroupFilter.h"
#include "Filters/HeatingSourceFilter.h"
#include "Filters/LightFilter.h"
#include "Filters/ShutterFilter.h"
#include "Filters/SwitchFilter.h"
#include "Filters/TemperatureSensorFilter.h"

std::unique_ptr<Filter> FilterFactory::TryCreateFilter(FilterType type, std::string_view id, IFilterStateStore* stateStore, const ILocalClock* clock) noexcept
{
    switch (type)
    {
        case FilterType::Switch: return std::make_unique<SwitchFilter>(id);
        case FilterType::Light: return std::make_unique<LightFilter>(id, stateStore, clock);
        case FilterType::Dimmer: return std::make_unique<DimmerFilter>(id, stateStore, clock);
        case FilterType::Shutter: return std::make_unique<ShutterFilter>(id);
        case FilterType::Climate: return std::make_unique<ClimateFilter>(id, stateStore, clock);
        case FilterType::DigitalPassthrough: return std::make_unique<DigitalPassthroughFilter>(id);
        case FilterType::HeatingSource: return std::make_unique<HeatingSourceFilter>(id);
        case FilterType::TemperatureSensor: return std::make_unique<TemperatureSensorFilter>(id);
        case FilterType::Group: return std::make_unique<GroupFilter>(id);
    }

    return nullptr;
}

std::unique_ptr<Filter> FilterFactory::TryCreateFilterByTypeName(std::string_view typeName, std::string_view id, IFilterStateStore* stateStore, const ILocalClock* clock) noexcept
{
    const auto type = GetFilterType(typeName);
    return type ? TryCreateFilter(*type, id, stateStore, clock) : nullptr;
}
