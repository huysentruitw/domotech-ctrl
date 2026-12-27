#include "FilterCollection.h"

#include "ConnectionsParser.h"

#include <IniReader.h>
#include <IniWriter.h>

#include <cinttypes>
#include <cstdio>

#ifndef NATIVE_BUILD
    #include "esp_random.h"
#else
    #include <random>
#endif

namespace
{
    uint32_t RandomUInt32() noexcept
    {
#ifndef NATIVE_BUILD
        return esp_random();
#else
        static std::mt19937 generator { std::random_device{}() };
        return generator();
#endif
    }

    using FilterSectionFn = FunctionRef<void(const FilterSection& section)>;

    bool ForEachFilterInFile(IStorage& storage, std::string_view fileName, FilterSectionFn onFilter) noexcept
    {
        IniReader iniReader;

        std::string id;
        std::string name;
        std::string typeName;
        std::string connections;
        std::string settings;
        std::string members;
        std::string schedule;

        auto finalizeFilter = [&]()
        {
            if (!id.empty() && !typeName.empty() && !connections.empty())
                onFilter({ .Id = id, .Name = name, .TypeName = typeName, .Connections = connections, .Settings = settings, .Members = members, .Schedule = schedule });

            id.clear();
            name.clear();
            typeName.clear();
            connections.clear();
            settings.clear();
            members.clear();
            schedule.clear();
        };

        iniReader.OnSection([&](std::string_view)
        {
            finalizeFilter();
        });

        iniReader.OnKeyValue([&](std::string_view section, std::string_view key, std::string_view value)
        {
            if (section != "Filter")
                return;

            if (key == "Id") id = value;
            else if (key == "Name") name = value;
            else if (key == "Type") typeName = value;
            else if (key == "Connections") connections = value;
            else if (key == "Settings") settings = value;
            else if (key == "Members") members = value;
            else if (key == "Schedule") schedule = value;
        });

        if (!storage.ReadFileInChunks(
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
        finalizeFilter();
        return true;
    }

    void WriteFilterSection(IniWriter& iniWriter, const FilterSection& section) noexcept
    {
        iniWriter.WriteSection("Filter");
        iniWriter.WriteKeyValue("Id", section.Id);
        iniWriter.WriteKeyValue("Name", section.Name);
        iniWriter.WriteKeyValue("Type", section.TypeName);
        iniWriter.WriteKeyValue("Connections", section.Connections);
        if (!section.Settings.empty())
            iniWriter.WriteKeyValue("Settings", section.Settings);
        if (!section.Members.empty())
            iniWriter.WriteKeyValue("Members", section.Members);
        if (!section.Schedule.empty())
            iniWriter.WriteKeyValue("Schedule", section.Schedule);
    }

    bool IsConnectedTo(std::string_view connections, uint8_t moduleAddress) noexcept
    {
        const auto mappings = TryParseConnections<MaxConnectionsPerFilter>(connections);
        for (size_t i = 0; mappings && i < mappings->Count(); i++)
        {
            if ((*mappings)[i].RemoteModule.Address == moduleAddress)
                return true;
        }

        return false;
    }
}

FilterCollection::FilterCollection(IStorage& storage, std::string_view fileName) noexcept
    : m_storage(storage)
    , m_fileName(fileName)
{
}

bool FilterCollection::LoadFromFile(FilterFactoryFn factory) noexcept
{
    struct StoredFilter
    {
        std::string Id;
        std::string Name;
        std::string TypeName;
        std::string Connections;
        std::string Settings;
        std::string Members;
        std::string Schedule;
    };

    // Read the whole file before creating any filter: a filter may read its own state file while it is created, and
    // doing that from within this read would stack the two reads on top of each other and overflow the task's stack
    std::vector<StoredFilter> storedFilters;
    const bool loaded = ForEachFilterInFile(m_storage, m_fileName,
        [&](const FilterSection& section)
        {
            storedFilters.push_back({
                .Id = std::string(section.Id),
                .Name = std::string(section.Name),
                .TypeName = std::string(section.TypeName),
                .Connections = std::string(section.Connections),
                .Settings = std::string(section.Settings),
                .Members = std::string(section.Members),
                .Schedule = std::string(section.Schedule),
            });
        });

    if (!loaded)
        return false;

    std::vector<std::shared_ptr<Filter>> pendingFilters;
    pendingFilters.reserve(storedFilters.size());
    for (const auto& stored : storedFilters)
    {
        if (auto filter = factory(stored.Id, stored.Name, stored.TypeName, stored.Connections, stored.Settings))
        {
            filter->TrySetMembers(stored.Members); // A filter that cannot have members ignores them
            filter->TrySetSchedule(stored.Schedule); // Without a schedule when it is invalid
            pendingFilters.push_back(std::move(filter));
        }
    }

    m_filters.clear();
    m_filters.reserve(pendingFilters.size());

    for (auto& filter : pendingFilters)
    {
        const std::string_view id = filter->GetId();
        m_filters.try_emplace(id, std::move(filter));
    }

    return true;
}

bool FilterCollection::Clear() noexcept
{
    m_storage.RemoveFile(m_fileName); // ignore result
    m_filters.clear();
    return true;
}

std::string FilterCollection::GenerateUnusedId() const noexcept
{
    char id[9];
    do
    {
        snprintf(id, sizeof(id), "%08" PRIx32, RandomUInt32());
    } while (TryGetFilterById(id));

    return id;
}

std::shared_ptr<Filter> FilterCollection::AddFilter(std::unique_ptr<Filter> filter, std::string_view connections) noexcept
{
    if (TryGetFilterById(filter->GetId()))
        return nullptr; // Filter with the same id already exists

    if (!AppendFilterToFile(m_fileName, *filter, connections))
        return nullptr; // Could not append filter to file

    std::shared_ptr<Filter> owned = std::move(filter);
    const std::string_view id = owned->GetId();
    m_filters.emplace(id, owned);
    return owned;
}

bool FilterCollection::RemoveFilter(std::string_view id) noexcept
{
    const auto it = m_filters.find(id);
    if (it == m_filters.end())
        return false;

    const bool removedFromFile = RemoveFromFile(
        [&](std::string_view filterId, std::string_view) { return filterId == id; });

    // Keeps `id` valid, as it may point into the filter
    const auto removedFilter = std::move(it->second);
    m_filters.erase(it);
    RemoveFromMembers(id);
    return removedFromFile;
}

std::vector<std::shared_ptr<Filter>> FilterCollection::RemoveFiltersConnectedTo(uint8_t moduleAddress) noexcept
{
    std::vector<std::shared_ptr<Filter>> removedFilters;

    RemoveFromFile(
        [&](std::string_view id, std::string_view connections)
        {
            if (!IsConnectedTo(connections, moduleAddress))
                return false;

            if (const auto it = m_filters.find(id); it != m_filters.end())
            {
                removedFilters.push_back(std::move(it->second));
                m_filters.erase(it);
            }

            return true;
        });

    for (const auto& filter : removedFilters)
        RemoveFromMembers(filter->GetId());

    return removedFilters;
}

void FilterCollection::RemoveFromMembers(std::string_view id) noexcept
{
    bool wasMember = false;
    for (const auto& [_, filter] : m_filters)
        wasMember |= filter->RemoveMember(id);

    if (!wasMember)
        return;

    // Not a problem when this fails: a member that does not exist is ignored
    RewriteFile(
        [&](IniWriter& iniWriter, const FilterSection& section)
        {
            const auto filter = TryGetFilterById(section.Id);
            const std::string members = filter ? filter->FormatMembers() : std::string(section.Members);

            FilterSection updated = section;
            updated.Members = members;
            WriteFilterSection(iniWriter, updated);
            return members != section.Members;
        });
}

std::shared_ptr<Filter> FilterCollection::TryGetFilterById(std::string_view id) const noexcept
{
    auto it = m_filters.find(id);
    if (it == m_filters.end())
        return nullptr;

    return it->second;
}

std::shared_ptr<Filter> FilterCollection::ReplaceFilter(std::unique_ptr<Filter> replacement, std::string_view connections) noexcept
{
    const std::string_view id = replacement->GetId();
    const auto it = m_filters.find(id);
    if (it == m_filters.end())
        return nullptr;

    const std::string replacementSettings = replacement->FormatSettings();
    const std::string replacementMembers = replacement->FormatMembers();
    const std::string replacementSchedule = replacement->GetSchedule().Format();
    bool replacedInFile = false;
    const bool rewritten = RewriteFile(
        [&](IniWriter& iniWriter, const FilterSection& section)
        {
            if (section.Id != id)
            {
                WriteFilterSection(iniWriter, section);
                return false;
            }

            WriteFilterSection(iniWriter, {
                .Id = id,
                .Name = replacement->GetName(),
                .TypeName = GetFilterTypeName(replacement->GetType()),
                .Connections = connections,
                .Settings = replacementSettings,
                .Members = replacementMembers,
                .Schedule = replacementSchedule,
            });
            replacedInFile = true;
            return true;
        });

    if (!rewritten || (!replacedInFile && !AppendFilterToFile(m_fileName, *replacement, connections)))
        return nullptr;

    m_filters.erase(it);

    std::shared_ptr<Filter> owned = std::move(replacement);
    m_filters.emplace(owned->GetId(), owned);
    return owned;
}

bool FilterCollection::RemoveFromFile(FilterPredicateFn shouldRemove) const noexcept
{
    return RewriteFile(
        [&](IniWriter& iniWriter, const FilterSection& section)
        {
            if (shouldRemove(section.Id, section.Connections))
                return true;

            WriteFilterSection(iniWriter, section);
            return false;
        });
}

bool FilterCollection::RewriteFile(FilterRewriteFn rewrite) const noexcept
{
    IniWriter iniWriter;
    bool changed = false;

    const bool read = ForEachFilterInFile(m_storage, m_fileName,
        [&](const FilterSection& section)
        {
            changed |= rewrite(iniWriter, section);
        });

    if (!read)
        return false;

    if (!changed)
        return true;

    if (iniWriter.GetContent().empty())
        return m_storage.RemoveFile(m_fileName);

    const std::string tempFileName = std::string(m_fileName) + ".tmp";
    if (!m_storage.WriteFile(tempFileName, iniWriter.GetContent()) || !m_storage.RenameFile(tempFileName, m_fileName))
    {
        m_storage.RemoveFile(tempFileName);
        return false;
    }

    return true;
}

bool FilterCollection::AppendFilterToFile(std::string_view fileName, const Filter& filter, std::string_view connections) const noexcept
{
    const std::string settings = filter.FormatSettings();
    const std::string members = filter.FormatMembers();
    const std::string schedule = filter.GetSchedule().Format();

    IniWriter iniWriter;
    WriteFilterSection(iniWriter, {
        .Id = filter.GetId(),
        .Name = filter.GetName(),
        .TypeName = GetFilterTypeName(filter.GetType()),
        .Connections = connections,
        .Settings = settings,
        .Members = members,
        .Schedule = schedule,
    });

    std::string content = iniWriter.GetContent();
    content.push_back('\n');
    return m_storage.AppendFile(fileName, content);
}
