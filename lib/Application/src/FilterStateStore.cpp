#include "FilterStateStore.h"

#include <IniReader.h>

#include <cctype>

namespace
{
    constexpr std::string_view Section = "State";
    constexpr std::string_view IdKey = "Id";
}

FilterStateStore::FilterStateStore(IStorage& storage) noexcept
    : m_storage(storage)
{
}

bool FilterStateStore::LoadState(std::string_view filterId, FunctionRef<void(std::string_view key, std::string_view value)> onValue) noexcept
{
    Values values;
    if (!TryReadState(GenerateFileName(filterId), filterId, values))
        return false;

    for (const auto& [key, value] : values)
        onValue(key, value);

    return true;
}

bool FilterStateStore::SaveState(std::string_view filterId, FunctionRef<void(IniWriter& iniWriter)> writeState) noexcept
{
    const std::string fileName = GenerateFileName(filterId);
    if (fileName.empty())
        return false;

    IniWriter iniWriter;
    iniWriter.WriteSection(Section);
    iniWriter.WriteKeyValue(IdKey, filterId);
    writeState(iniWriter);

    return m_storage.WriteFile(fileName, iniWriter.GetContent());
}

bool FilterStateStore::RemoveState(std::string_view filterId) noexcept
{
    const std::string fileName = GenerateFileName(filterId);

    Values values;
    return TryReadState(fileName, filterId, values) && m_storage.RemoveFile(fileName);
}

bool FilterStateStore::RenameState(std::string_view filterId, std::string_view newFilterId) noexcept
{
    const std::string fileName = GenerateFileName(filterId);

    Values values;
    if (!TryReadState(fileName, filterId, values))
        return false;

    const bool saved = SaveState(newFilterId,
        [&](IniWriter& iniWriter)
        {
            for (const auto& [key, value] : values)
                iniWriter.WriteKeyValue(key, value);
        });

    if (saved && fileName != GenerateFileName(newFilterId))
        m_storage.RemoveFile(fileName);

    return saved;
}

std::string FilterStateStore::GenerateFileName(std::string_view filterId) noexcept
{
    constexpr std::string_view prefix = "State_";
    constexpr std::string_view extension = ".ini";
    constexpr size_t maxIdLength = 32;

    std::string result(prefix);
    result.reserve(prefix.size() + maxIdLength + extension.size());

    for (char c : filterId)
    {
        if (result.size() == prefix.size() + maxIdLength)
            break;

        if (c == ' ')
        {
            result.push_back('-');
            continue;
        }

        const char lower = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if ((lower >= 'a' && lower <= 'z') || (lower >= '0' && lower <= '9') || lower == '_' || lower == '-')
            result.push_back(lower);
    }

    if (result.size() == prefix.size())
        return {};

    result.append(extension);
    return result;
}

bool FilterStateStore::TryReadState(std::string_view fileName, std::string_view filterId, Values& values) const noexcept
{
    if (fileName.empty())
        return false;

    std::string id;
    IniReader iniReader;
    iniReader.OnKeyValue([&](std::string_view section, std::string_view key, std::string_view value)
    {
        if (section != Section)
            return;

        if (key == IdKey)
            id = value;
        else
            values.emplace_back(key, value);
    });

    if (!m_storage.ReadFileInChunks(
        fileName,
        [&](const char* chunk, size_t chunkSize)
        {
            iniReader.Feed(chunk, chunkSize);
            return true;
        }))
    {
        return false;
    }

    iniReader.Finalize();

    if (id != filterId)
    {
        values.clear();
        return false;
    }

    return true;
}
