#pragma once

#include "Filter.h"

#include <functional>
#include <memory>
#include <string>
#include <string_view>

class FilterFactory final
{
public:
    FilterFactory() = delete; // Prevent instantiation of static class
    
    static std::unique_ptr<Filter> TryCreateFilterByTypeName(std::string_view typeName, std::string_view id) noexcept;
    static std::string GetKnownFiltersIni() noexcept;

    // Calls onFilterIni with the descriptor of each known filter, one at a time, so callers can
    // stream them without building the whole document. Stops when onFilterIni returns false.
    // Returns false if it was stopped early.
    static bool ForEachKnownFilterIni(const std::function<bool(std::string_view ini)>& onFilterIni) noexcept;
};
