#pragma once

#include <FunctionRef.h>
#include <IniWriter.h>

#include <string_view>

class IFilterStateStore
{
public:
    virtual ~IFilterStateStore() = default;

    virtual bool LoadState(std::string_view filterId, FunctionRef<void(std::string_view key, std::string_view value)> onValue) noexcept = 0;
    virtual bool SaveState(std::string_view filterId, FunctionRef<void(IniWriter& iniWriter)> writeState) noexcept = 0;
};
