#pragma once

#include <Filter.h>
#include <IStorage.h>

#include <FunctionRef.h>

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

using FilterFactoryFn = FunctionRef<std::unique_ptr<Filter>(std::string_view id, std::string_view typeName, std::string_view connections, std::string_view settings)>;
using FilterPredicateFn = FunctionRef<bool(std::string_view id, std::string_view connections)>;

struct FilterSection
{
    std::string_view Id;
    std::string_view TypeName;
    std::string_view Connections;
    std::string_view Settings;
};

class IniWriter;

class FilterCollection final
{
private:
    using FilterMap = std::unordered_map<std::string_view, std::shared_ptr<Filter>>;

    class FilterIterator final
    {
    public:
        explicit FilterIterator(FilterMap::const_iterator it) : m_it(it) { }
        const std::shared_ptr<Filter>& operator*() const noexcept { return m_it->second; }
        const std::shared_ptr<Filter>* operator->() const noexcept { return &m_it->second; }
        FilterIterator& operator++() noexcept { ++m_it; return *this; }
        bool operator==(const FilterIterator& other) const noexcept { return m_it == other.m_it; }
        bool operator!=(const FilterIterator& other) const noexcept { return m_it != other.m_it; }

    private:
        FilterMap::const_iterator m_it;
    };

public:
    FilterCollection(IStorage& storage, std::string_view fileName) noexcept;

    bool LoadFromFile(FilterFactoryFn factory) noexcept;
    bool Clear() noexcept;

    std::shared_ptr<Filter> AddFilter(std::unique_ptr<Filter> filter, std::string_view connections) noexcept;
    bool RemoveFilter(std::string_view id) noexcept;
    std::vector<std::shared_ptr<Filter>> RemoveFiltersConnectedTo(uint8_t moduleAddress) noexcept;

    // Swaps the filter with the given id for another one, which may have a different id (rename), in place in the file.
    // Returns nullptr, and leaves both the collection and the file as they were, when there is no filter with that id,
    // when the replacement's id is taken by another filter, or when the file could not be written.
    std::shared_ptr<Filter> ReplaceFilter(std::string_view id, std::unique_ptr<Filter> replacement, std::string_view connections) noexcept;

    std::shared_ptr<Filter> TryGetFilterById(std::string_view id) const noexcept;

    auto begin() const noexcept { return FilterIterator { m_filters.begin() }; }
    auto end() const noexcept { return FilterIterator { m_filters.end() }; }

private:
    IStorage& m_storage;
    std::string m_fileName;

    FilterMap m_filters;

    // Writes the sections to keep for one filter of the file; returns true when that changed the filter
    using FilterRewriteFn = FunctionRef<bool(IniWriter& iniWriter, const FilterSection& section)>;

    bool RewriteFile(FilterRewriteFn rewrite) const noexcept;
    bool RemoveFromFile(FilterPredicateFn shouldRemove) const noexcept;

    bool AppendFilterToFile(std::string_view fileName, const Filter& filter, std::string_view connections) const noexcept;
};
