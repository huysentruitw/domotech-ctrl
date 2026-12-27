#pragma once

#include "CreateFilterResult.h"
#include "ModuleCollection.h"

#include <Filter.h>
#include <Pin.h>

#include <memory>
#include <optional>
#include <string_view>
#include <vector>

// A wire between a filter and a module
struct PinConnection
{
    PinDirection Direction; // Of the pin of the filter
    std::shared_ptr<Pin> FilterPin;
    std::shared_ptr<Pin> ModulePin;

    const std::shared_ptr<Pin>& InputPin() const noexcept { return Direction == PinDirection::Input ? FilterPin : ModulePin; }
    const std::shared_ptr<Pin>& OutputPin() const noexcept { return Direction == PinDirection::Input ? ModulePin : FilterPin; }

    bool operator==(const PinConnection&) const noexcept = default;
};

using PinConnections = std::vector<PinConnection>;

// Finds everything that is wrong with the connections, so that making them cannot fail
std::optional<PinConnections> TryResolveConnections(const Filter& filter, const ModuleCollection& modules, std::string_view text, CreateFilterResult& result) noexcept;

// Leaves out what else is connected to the filter: groups and Home Assistant devices
PinConnections FindConnections(const Filter& filter, const ModuleCollection& modules) noexcept;

// Does not touch the connections that stay: making one again can switch a relay, or look like a press on a button
void ChangeConnections(Filter& filter, const PinConnections& current, const PinConnections& wanted) noexcept;
