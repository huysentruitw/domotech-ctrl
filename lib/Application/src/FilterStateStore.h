#pragma once

#include <IFilterStateStore.h>
#include <IStorage.h>

#include <string>
#include <string_view>
#include <utility>
#include <vector>

// One file per filter. The file holds the filter id too, because different ids can map to the same file name:
// a filter never gets, renames or removes the state of another one.
class FilterStateStore final : public IFilterStateStore
{
public:
    explicit FilterStateStore(IStorage& storage) noexcept;

    bool LoadState(std::string_view filterId, FunctionRef<void(std::string_view key, std::string_view value)> onValue) noexcept override;
    bool SaveState(std::string_view filterId, FunctionRef<void(IniWriter& iniWriter)> writeState) noexcept override;

    bool RemoveState(std::string_view filterId) noexcept;
    bool RenameState(std::string_view filterId, std::string_view newFilterId) noexcept;

private:
    using Values = std::vector<std::pair<std::string, std::string>>;

    IStorage& m_storage;

    static std::string GenerateFileName(std::string_view filterId) noexcept;
    bool TryReadState(std::string_view fileName, std::string_view filterId, Values& values) const noexcept;
};
