#include <unity.h>

#include <FilterStateStore.h>

#include "../../Mocks/MockStorage.h"

#include <memory>
#include <string>

namespace
{
    std::unique_ptr<MockStorage> storage;
    std::unique_ptr<FilterStateStore> store;

    void SaveNight(std::string_view filterId)
    {
        store->SaveState(filterId, [](IniWriter& iniWriter) { iniWriter.WriteKeyValue("Preset", "Night"); });
    }

    std::string Load(std::string_view filterId)
    {
        std::string loaded;
        store->LoadState(filterId, [&](std::string_view key, std::string_view value) { loaded.append(key).append("=").append(value).append(";"); });
        return loaded;
    }

    bool Exists(std::string_view fileName)
    {
        return storage->ReadFileInChunks(fileName, [](const char*, size_t) { return true; });
    }
}

void setUp(void)
{
    storage = std::make_unique<MockStorage>();
    store = std::make_unique<FilterStateStore>(*storage);
}

void tearDown(void)
{
    store.reset();
    storage.reset();
}

void SaveState_WritesAFileNamedAfterTheId()
{
    // Act
    SaveNight("3fa9c2e1");

    // Assert
    std::string content;
    storage->ReadFileInChunks("State_3fa9c2e1.ini", [&](const char* chunk, size_t size) { content.append(chunk, size); return true; });
    TEST_ASSERT_EQUAL_STRING("[State]\nPreset=Night\n", content.c_str());
}

void LoadState_ReturnsWhatWasSaved()
{
    // Arrange
    SaveNight("3fa9c2e1");

    // Act & Assert
    TEST_ASSERT_EQUAL_STRING("Preset=Night;", Load("3fa9c2e1").c_str());
}

void LoadState_OfAnotherFilter_Fails()
{
    // Arrange
    SaveNight("3fa9c2e1");

    // Act & Assert
    TEST_ASSERT_FALSE(store->LoadState("0b17d4aa", [](std::string_view, std::string_view) { TEST_FAIL(); }));
}

void RemoveState_RemovesTheFile()
{
    // Arrange
    SaveNight("3fa9c2e1");

    // Act & Assert
    TEST_ASSERT_TRUE(store->RemoveState("3fa9c2e1"));
    TEST_ASSERT_FALSE(Exists("State_3fa9c2e1.ini"));
}

void RemoveState_NoState_Fails()
{
    TEST_ASSERT_FALSE(store->RemoveState("3fa9c2e1"));
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(SaveState_WritesAFileNamedAfterTheId);
    RUN_TEST(LoadState_ReturnsWhatWasSaved);
    RUN_TEST(LoadState_OfAnotherFilter_Fails);
    RUN_TEST(RemoveState_RemovesTheFile);
    RUN_TEST(RemoveState_NoState_Fails);

    return UNITY_END();
}
