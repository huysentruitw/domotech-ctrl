#include <unity.h>
#include <memory>
#include <vector>

#include <FilterCollection.h>
#include <Filter.h>
#include <Filters/HeatingSourceFilter.h>
#include <string>
#include "../../Mocks/MockFilter.h"
#include "../../Mocks/MockStorage.h"

static MockStorage mockStorage;

void setUp(void)
{
    // Setup for each test
}

void tearDown(void)
{
    // Cleanup after each test
}

void FilterCollection_Constructor_FileMissing_InitializesEmpty()
{
    // Arrange & Act
    FilterCollection collection(mockStorage, "filters.ini");

    // Assert
    int count = 0;
    for (const auto& filter : collection)
    {
        (void)filter;
        count++;
    }

    TEST_ASSERT_EQUAL(0, count);
}

void FilterCollection_Constructor_FileWithContent_LoadsFilters()
{
    // Arrange
    mockStorage.Format();
    mockStorage.AddTestFile("filters.ini", "[Filter]\nId=TestFilter\nName=Test filter\nType=Switch\nConnections=ABC\n");
    FilterCollection collection(mockStorage, "filters.ini");
    
    // Create a simple factory that properly converts string_views to strings
    auto factory = [](std::string_view id, std::string_view, std::string_view typeName, std::string_view connections, std::string_view)
    {
        return std::make_unique<MockFilter>(id);
    };

    // Act
    bool result = collection.LoadFromFile(factory);

    // Assert
    TEST_ASSERT_TRUE(result);
    TEST_ASSERT_NOT_NULL(collection.TryGetFilterById("TestFilter"));
}

void FilterCollection_AddFilter_AddsSingleFilter()
{
    // Arrange
    FilterCollection collection(mockStorage, "filters.ini");
    auto filter = std::make_unique<MockFilter>("filter1");

    // Act
    auto result = collection.AddFilter(std::move(filter), "connections");

    // Assert
    TEST_ASSERT_NOT_NULL(result.get());
    TEST_ASSERT_EQUAL_STRING("filter1", result->GetId().data());
}

void FilterCollection_AddFilter_AddsMultipleFilters()
{
    // Arrange
    FilterCollection collection(mockStorage, "filters.ini");

    // Act
    auto filter1 = collection.AddFilter(std::make_unique<MockFilter>("filter1"), "conn1");
    auto filter2 = collection.AddFilter(std::make_unique<MockFilter>("filter2"), "conn2");
    auto filter3 = collection.AddFilter(std::make_unique<MockFilter>("filter3"), "conn3");

    // Assert
    TEST_ASSERT_NOT_NULL(filter1.get());
    TEST_ASSERT_NOT_NULL(filter2.get());
    TEST_ASSERT_NOT_NULL(filter3.get());
}

void FilterCollection_TryGetFilterById_ReturnsFilterIfExists()
{
    // Arrange
    FilterCollection collection(mockStorage, "filters.ini");
    collection.AddFilter(std::make_unique<MockFilter>("test_filter"), "connections");

    // Act
    auto filter = collection.TryGetFilterById("test_filter");

    // Assert
    TEST_ASSERT_NOT_NULL(filter.get());
    TEST_ASSERT_EQUAL_STRING("test_filter", filter->GetId().data());
    TEST_ASSERT_EQUAL(FilterType::Switch, filter->GetType());
}

void FilterCollection_TryGetFilterById_ReturnsNullIfNotExists()
{
    // Arrange
    FilterCollection collection(mockStorage, "filters.ini");
    collection.AddFilter(std::make_unique<MockFilter>("filter1"), "connections");

    // Act
    auto filter = collection.TryGetFilterById("nonexistent");

    // Assert
    TEST_ASSERT_NULL(filter.get());
}

void FilterCollection_Clear_RemovesAllFilters()
{
    // Arrange
    FilterCollection collection(mockStorage, "filters.ini");
    collection.AddFilter(std::make_unique<MockFilter>("filter1"), "conn1");
    collection.AddFilter(std::make_unique<MockFilter>("filter2"), "conn2");

    // Act
    bool result = collection.Clear();

    // Assert
    TEST_ASSERT_TRUE(result);
    TEST_ASSERT_NULL(collection.TryGetFilterById("filter1").get());
    TEST_ASSERT_NULL(collection.TryGetFilterById("filter2").get());
}

void FilterCollection_Iterator_IteratesAllFilters()
{
    // Arrange
    FilterCollection collection(mockStorage, "filters.ini");
    collection.AddFilter(std::make_unique<MockFilter>("filter1"), "conn1");
    collection.AddFilter(std::make_unique<MockFilter>("filter2"), "conn2");
    collection.AddFilter(std::make_unique<MockFilter>("filter3"), "conn3");

    // Act & Assert
    int count = 0;
    for (const auto& filter : collection)
    {
        count++;
        TEST_ASSERT_NOT_NULL(filter.get());
    }

    TEST_ASSERT_EQUAL(3, count);
}

void FilterCollection_AddFilter_ReturnsSharedPointer()
{
    // Arrange
    FilterCollection collection(mockStorage, "filters.ini");
    auto filter = std::make_unique<MockFilter>("filter1");

    // Act
    auto sharedPtr = collection.AddFilter(std::move(filter), "connections");

    // Assert
    TEST_ASSERT_NOT_NULL(sharedPtr.get());
    // Verify same instance can be retrieved
    auto retrieved = collection.TryGetFilterById("filter1");
    TEST_ASSERT_EQUAL_PTR(sharedPtr.get(), retrieved.get());
}

void FilterCollection_RemoveFiltersConnectedTo_RemovesOnlyConnectedFilters()
{
    // Arrange
    MockStorage storage;
    FilterCollection collection(storage, "filters.ini");
    collection.AddFilter(std::make_unique<MockFilter>("filter1"), "I0=A12:O0");
    collection.AddFilter(std::make_unique<MockFilter>("filter2"), "I0=A13:O0,O0=A12:I1");
    collection.AddFilter(std::make_unique<MockFilter>("filter3"), "I0=A13:O1");

    // Act
    const auto removed = collection.RemoveFiltersConnectedTo(12);

    // Assert
    TEST_ASSERT_EQUAL(2, removed.size());
    TEST_ASSERT_NULL(collection.TryGetFilterById("filter1").get());
    TEST_ASSERT_NULL(collection.TryGetFilterById("filter2").get());
    TEST_ASSERT_NOT_NULL(collection.TryGetFilterById("filter3").get());

    FilterCollection reloaded(storage, "filters.ini");
    std::vector<std::string> loaded;
    reloaded.LoadFromFile([&](std::string_view id, std::string_view, std::string_view, std::string_view connections, std::string_view) -> std::unique_ptr<Filter>
    {
        loaded.push_back(std::string(id) + "|" + std::string(connections));
        return std::make_unique<MockFilter>(id);
    });
    TEST_ASSERT_EQUAL(1, loaded.size());
    TEST_ASSERT_EQUAL_STRING("filter3|I0=A13:O1", loaded[0].c_str());
}

void FilterCollection_RemoveFiltersConnectedTo_NoMatch_RemovesNothing()
{
    // Arrange
    FilterCollection collection(mockStorage, "filters.ini");
    collection.AddFilter(std::make_unique<MockFilter>("filter1"), "I0=A12:O0");

    // Act
    const auto removed = collection.RemoveFiltersConnectedTo(1);

    // Assert
    TEST_ASSERT_EQUAL(0, removed.size());
    TEST_ASSERT_NOT_NULL(collection.TryGetFilterById("filter1").get());
}

void FilterCollection_RemoveFiltersConnectedTo_LastFilter_RemovesFile()
{
    // Arrange
    MockStorage storage;
    FilterCollection collection(storage, "filters.ini");
    collection.AddFilter(std::make_unique<MockFilter>("filter1"), "I0=A12:O0");

    // Act
    collection.RemoveFiltersConnectedTo(12);

    // Assert
    FilterCollection reloaded(storage, "filters.ini");
    TEST_ASSERT_FALSE(reloaded.LoadFromFile([](std::string_view id, std::string_view, std::string_view, std::string_view, std::string_view) -> std::unique_ptr<Filter>
    {
        return std::make_unique<MockFilter>(id);
    }));
}

void FilterCollection_RemoveFilter_RemovesFromMemoryAndFile()
{
    // Arrange
    MockStorage storage;
    FilterCollection collection(storage, "filters.ini");
    collection.AddFilter(std::make_unique<MockFilter>("one"), "I0=A1:O0");
    collection.AddFilter(std::make_unique<MockFilter>("two"), "I0=A2:O1");
    collection.AddFilter(std::make_unique<MockFilter>("three"), "I0=A3:O2");

    // Act
    const bool removed = collection.RemoveFilter("two");

    // Assert
    TEST_ASSERT_TRUE(removed);
    TEST_ASSERT_NULL(collection.TryGetFilterById("two").get());
    TEST_ASSERT_NOT_NULL(collection.TryGetFilterById("one").get());

    FilterCollection reloaded(storage, "filters.ini");
    std::vector<std::string> loaded;
    reloaded.LoadFromFile([&](std::string_view id, std::string_view, std::string_view typeName, std::string_view connections, std::string_view)
    {
        loaded.push_back(std::string(id) + "|" + std::string(typeName) + "|" + std::string(connections));
        return std::unique_ptr<Filter>(std::make_unique<MockFilter>(id));
    });

    TEST_ASSERT_EQUAL(2, loaded.size());
    TEST_ASSERT_EQUAL_STRING("one|Switch|I0=A1:O0", loaded[0].c_str());
    TEST_ASSERT_EQUAL_STRING("three|Switch|I0=A3:O2", loaded[1].c_str());
    TEST_ASSERT_NOT_NULL(reloaded.TryGetFilterById("three").get());
}

void FilterCollection_RemoveFilter_LastFilter_RemovesFile()
{
    // Arrange
    MockStorage storage;
    FilterCollection collection(storage, "filters.ini");
    collection.AddFilter(std::make_unique<MockFilter>("only"), "I0=A1:O0");

    // Act
    const bool removed = collection.RemoveFilter("only");

    // Assert
    TEST_ASSERT_TRUE(removed);
    FilterCollection reloaded(storage, "filters.ini");
    TEST_ASSERT_FALSE(reloaded.LoadFromFile([](std::string_view, std::string_view, std::string_view, std::string_view, std::string_view) { return std::unique_ptr<Filter>(); }));
}

void FilterCollection_RemoveFilter_Unknown_ReturnsFalse()
{
    // Arrange
    MockStorage storage;
    FilterCollection collection(storage, "filters.ini");

    // Act & Assert
    TEST_ASSERT_FALSE(collection.RemoveFilter("missing"));
}

static std::vector<std::string> ReloadFilters(MockStorage& storage)
{
    FilterCollection reloaded(storage, "filters.ini");
    std::vector<std::string> loaded;
    reloaded.LoadFromFile([&](std::string_view id, std::string_view, std::string_view typeName, std::string_view connections, std::string_view)
    {
        loaded.push_back(std::string(id) + "|" + std::string(typeName) + "|" + std::string(connections));
        return std::unique_ptr<Filter>(std::make_unique<MockFilter>(id));
    });
    return loaded;
}

void FilterCollection_ReplaceFilter_ReplacesInPlaceInMemoryAndFile()
{
    // Arrange
    MockStorage storage;
    FilterCollection collection(storage, "filters.ini");
    collection.AddFilter(std::make_unique<MockFilter>("one"), "I0=A1:O0");
    const auto original = collection.AddFilter(std::make_unique<MockFilter>("two"), "I0=A2:O1");
    collection.AddFilter(std::make_unique<MockFilter>("three"), "I0=A3:O2");

    // Act
    const auto replacement = collection.ReplaceFilter(std::make_unique<MockFilter>("two"), "I0=A4:O3");

    // Assert
    TEST_ASSERT_NOT_NULL(replacement.get());
    TEST_ASSERT_TRUE(collection.TryGetFilterById("two") == replacement);
    TEST_ASSERT_TRUE(replacement != original);

    const auto loaded = ReloadFilters(storage);
    TEST_ASSERT_EQUAL(3, loaded.size());
    TEST_ASSERT_EQUAL_STRING("one|Switch|I0=A1:O0", loaded[0].c_str());
    TEST_ASSERT_EQUAL_STRING("two|Switch|I0=A4:O3", loaded[1].c_str());
    TEST_ASSERT_EQUAL_STRING("three|Switch|I0=A3:O2", loaded[2].c_str());
}

void FilterCollection_ReplaceFilter_Unknown_ReturnsNull()
{
    // Arrange
    MockStorage storage;
    FilterCollection collection(storage, "filters.ini");
    collection.AddFilter(std::make_unique<MockFilter>("one"), "I0=A1:O0");

    // Act & Assert
    TEST_ASSERT_NULL(collection.ReplaceFilter(std::make_unique<MockFilter>("missing"), "I0=A1:O0").get());
    TEST_ASSERT_NULL(collection.TryGetFilterById("missing").get());
    TEST_ASSERT_EQUAL(1, ReloadFilters(storage).size());
}

void FilterCollection_Settings_AreStoredAndSurviveRewrites()
{
    // Arrange
    MockStorage storage;
    FilterCollection collection(storage, "filters.ini");
    auto heating = std::make_unique<HeatingSourceFilter>("heating");
    heating->TryApplySettings("StartDelay:60");
    collection.AddFilter(std::move(heating), "I0=A1:O0");
    collection.AddFilter(std::make_unique<MockFilter>("other"), "I0=A2:O1");

    // Act
    collection.RemoveFilter("other");

    // Assert
    FilterCollection reloaded(storage, "filters.ini");
    std::string settings = "<none>";
    reloaded.LoadFromFile([&](std::string_view id, std::string_view, std::string_view, std::string_view, std::string_view filterSettings)
    {
        settings = std::string(filterSettings);
        return std::unique_ptr<Filter>(std::make_unique<MockFilter>(id));
    });
    TEST_ASSERT_EQUAL_STRING("StartDelay:60,PumpOverrun:300", settings.c_str());
}

void FilterCollection_FilterWithoutSettings_WritesNoSettingsLine()
{
    // Arrange
    MockStorage storage;
    FilterCollection collection(storage, "filters.ini");
    auto filter = std::make_unique<MockFilter>("one");
    filter->SetName("Living room");

    // Act
    collection.AddFilter(std::move(filter), "I0=A1:O0");

    // Assert
    std::string content;
    storage.ReadFileInChunks("filters.ini", [&](const char* chunk, size_t size) { content.append(chunk, size); return true; });
    TEST_ASSERT_EQUAL_STRING("[Filter]\nId=one\nName=Living room\nType=Switch\nConnections=I0=A1:O0\n\n", content.c_str());
}

void FilterCollection_Name_IsStoredAndLoaded()
{
    // Arrange
    MockStorage storage;
    FilterCollection collection(storage, "filters.ini");
    auto filter = std::make_unique<MockFilter>("one");
    filter->SetName("Living room");
    collection.AddFilter(std::move(filter), "I0=A1:O0");

    // Act
    std::string loadedName;
    FilterCollection reloaded(storage, "filters.ini");
    reloaded.LoadFromFile([&](std::string_view id, std::string_view name, std::string_view, std::string_view, std::string_view)
    {
        loadedName = name;
        return std::unique_ptr<Filter>(std::make_unique<MockFilter>(id));
    });

    // Assert
    TEST_ASSERT_EQUAL_STRING("Living room", loadedName.c_str());
}

void FilterCollection_ReplaceFilter_StoresTheNameOfTheReplacement()
{
    // Arrange
    MockStorage storage;
    FilterCollection collection(storage, "filters.ini");
    collection.AddFilter(std::make_unique<MockFilter>("one"), "I0=A1:O0");
    auto replacement = std::make_unique<MockFilter>("one");
    replacement->SetName("Kitchen");

    // Act
    collection.ReplaceFilter(std::move(replacement), "I0=A1:O0");

    // Assert
    std::string content;
    storage.ReadFileInChunks("filters.ini", [&](const char* chunk, size_t size) { content.append(chunk, size); return true; });
    TEST_ASSERT_TRUE(content.find("Id=one\nName=Kitchen\n") != std::string::npos);
}

void FilterCollection_GenerateUnusedId_IsEightHexDigitsNotInUse()
{
    // Arrange
    MockStorage storage;
    FilterCollection collection(storage, "filters.ini");

    // Act
    const std::string id = collection.GenerateUnusedId();
    collection.AddFilter(std::make_unique<MockFilter>(id), "I0=A1:O0");
    const std::string other = collection.GenerateUnusedId();

    // Assert
    TEST_ASSERT_EQUAL(8, id.length());
    TEST_ASSERT_EQUAL(std::string::npos, id.find_first_not_of("0123456789abcdef"));
    TEST_ASSERT_TRUE(id != other);
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(FilterCollection_Settings_AreStoredAndSurviveRewrites);
    RUN_TEST(FilterCollection_FilterWithoutSettings_WritesNoSettingsLine);
    RUN_TEST(FilterCollection_Name_IsStoredAndLoaded);
    RUN_TEST(FilterCollection_ReplaceFilter_StoresTheNameOfTheReplacement);
    RUN_TEST(FilterCollection_GenerateUnusedId_IsEightHexDigitsNotInUse);
    RUN_TEST(FilterCollection_ReplaceFilter_ReplacesInPlaceInMemoryAndFile);
    RUN_TEST(FilterCollection_ReplaceFilter_Unknown_ReturnsNull);
    RUN_TEST(FilterCollection_Constructor_FileMissing_InitializesEmpty);
    RUN_TEST(FilterCollection_Constructor_FileWithContent_LoadsFilters);
    RUN_TEST(FilterCollection_AddFilter_AddsSingleFilter);
    RUN_TEST(FilterCollection_AddFilter_AddsMultipleFilters);
    RUN_TEST(FilterCollection_TryGetFilterById_ReturnsFilterIfExists);
    RUN_TEST(FilterCollection_TryGetFilterById_ReturnsNullIfNotExists);
    RUN_TEST(FilterCollection_Clear_RemovesAllFilters);
    RUN_TEST(FilterCollection_Iterator_IteratesAllFilters);
    RUN_TEST(FilterCollection_AddFilter_ReturnsSharedPointer);
    RUN_TEST(FilterCollection_RemoveFiltersConnectedTo_RemovesOnlyConnectedFilters);
    RUN_TEST(FilterCollection_RemoveFiltersConnectedTo_NoMatch_RemovesNothing);
    RUN_TEST(FilterCollection_RemoveFiltersConnectedTo_LastFilter_RemovesFile);
    RUN_TEST(FilterCollection_RemoveFilter_RemovesFromMemoryAndFile);
    RUN_TEST(FilterCollection_RemoveFilter_LastFilter_RemovesFile);
    RUN_TEST(FilterCollection_RemoveFilter_Unknown_ReturnsFalse);
    
    return UNITY_END();
}
