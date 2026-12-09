#include "FilterStateStore.h"

#include <IniReader.h>

namespace
{
    constexpr std::string_view Section = "State";
}

FilterStateStore::FilterStateStore(IStorage& storage) noexcept
    : m_storage(storage)
{
}

bool FilterStateStore::LoadState(std::string_view filterId, FunctionRef<void(std::string_view key, std::string_view value)> onValue) noexcept
{
    IniReader iniReader;
    iniReader.OnKeyValue([&](std::string_view section, std::string_view key, std::string_view value)
    {
        if (section == Section)
            onValue(key, value);
    });

    if (!m_storage.ReadFileInChunks(
        GetFileName(filterId),
        [&](const char* chunk, size_t chunkSize)
        {
            iniReader.Feed(chunk, chunkSize);
            return true;
        }))
    {
        return false;
    }

    iniReader.Finalize();
    return true;
}

bool FilterStateStore::SaveState(std::string_view filterId, FunctionRef<void(IniWriter& iniWriter)> writeState) noexcept
{
    IniWriter iniWriter;
    iniWriter.WriteSection(Section);
    writeState(iniWriter);

    return m_storage.WriteFile(GetFileName(filterId), iniWriter.GetContent());
}

bool FilterStateStore::RemoveState(std::string_view filterId) noexcept
{
    return m_storage.RemoveFile(GetFileName(filterId));
}

std::string FilterStateStore::GetFileName(std::string_view filterId) noexcept
{
    return std::string("State_").append(filterId).append(".ini");
}
