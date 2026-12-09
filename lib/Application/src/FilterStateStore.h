#pragma once

#include <IFilterStateStore.h>
#include <IStorage.h>

#include <string>
#include <string_view>

class FilterStateStore final : public IFilterStateStore
{
public:
    explicit FilterStateStore(IStorage& storage) noexcept;

    bool LoadState(std::string_view filterId, FunctionRef<void(std::string_view key, std::string_view value)> onValue) noexcept override;
    bool SaveState(std::string_view filterId, FunctionRef<void(IniWriter& iniWriter)> writeState) noexcept override;

    bool RemoveState(std::string_view filterId) noexcept;

private:
    IStorage& m_storage;

    static std::string GetFileName(std::string_view filterId) noexcept;
};
