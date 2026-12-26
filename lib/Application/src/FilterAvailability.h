#pragma once

#include "FilterCollection.h"
#include "ModuleCollection.h"

#include <map>
#include <string>

using AvailabilityByFilterId = std::map<std::string, bool>;

// A filter is unavailable when a module that it controls or measures with does not answer
AvailabilityByFilterId DetermineFilterAvailability(const FilterCollection& filters, const ModuleCollection& modules) noexcept;
