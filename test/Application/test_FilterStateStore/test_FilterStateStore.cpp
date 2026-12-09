#include <unity.h>

#include <FilterStateStore.h>

#include "../../Mocks/MockStorage.h"

#include <memory>
#include <string>
#include <vector>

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

void SaveState_WritesAFileWithTheId()
{
    // Act
    SaveNight("Living room");

    // Assert
    std::string content;
    storage->ReadFileInChunks("State_living-room.ini", [&](const char* chunk, size_t size) { content.append(chunk, size); return true; });
    TEST_ASSERT_EQUAL_STRING("[State]\nId=Living room\nPreset=Night\n", content.c_str());
}

void LoadState_ReturnsWhatWasSaved()
{
    // Arrange
    SaveNight("Living room");

    // Act & Assert
    TEST_ASSERT_EQUAL_STRING("Preset=Night;", Load("Living room").c_str());
}

void LoadState_NoFile_Fails()
{
    TEST_ASSERT_FALSE(store->LoadState("Living room", [](std::string_view, std::string_view) { TEST_FAIL(); }));
}

void LoadState_FileOfAnotherIdWithTheSameName_Fails()
{
    // Arrange
    SaveNight("Living room");

    // Act & Assert
    TEST_ASSERT_FALSE(store->LoadState("living-room", [](std::string_view, std::string_view) { TEST_FAIL(); }));
}

void SaveState_FileName_KeepsOnlySafeCharacters()
{
    // Act
    SaveNight("Kitchen_1/../é");

    // Assert
    TEST_ASSERT_TRUE(Exists("State_kitchen_1.ini"));
    TEST_ASSERT_EQUAL_STRING("Preset=Night;", Load("Kitchen_1/../é").c_str());
}

void SaveState_FileName_IsTruncated()
{
    // Act
    SaveNight("this_is_a_very_long_id_that_exceeds_the_maximum_allowed_length");

    // Assert
    TEST_ASSERT_TRUE(Exists("State_this_is_a_very_long_id_that_exce.ini"));
}

void SaveState_IdWithoutUsableCharacters_Fails()
{
    TEST_ASSERT_FALSE(store->SaveState("", [](IniWriter&) { }));
    TEST_ASSERT_FALSE(store->SaveState("@#$", [](IniWriter&) { }));
}

void RemoveState_RemovesTheFile()
{
    // Arrange
    SaveNight("Living room");

    // Act & Assert
    TEST_ASSERT_TRUE(store->RemoveState("Living room"));
    TEST_ASSERT_FALSE(Exists("State_living-room.ini"));
}

void RemoveState_FileOfAnotherId_LeavesIt()
{
    // Arrange
    SaveNight("Living room");

    // Act & Assert
    TEST_ASSERT_FALSE(store->RemoveState("living-room"));
    TEST_ASSERT_TRUE(Exists("State_living-room.ini"));
}

void RenameState_MovesTheState()
{
    // Arrange
    SaveNight("Living room");

    // Act & Assert
    TEST_ASSERT_TRUE(store->RenameState("Living room", "Bedroom"));
    TEST_ASSERT_FALSE(Exists("State_living-room.ini"));
    TEST_ASSERT_EQUAL_STRING("Preset=Night;", Load("Bedroom").c_str());
}

void RenameState_SameFileName_KeepsTheFile()
{
    // Arrange
    SaveNight("Living room");

    // Act & Assert
    TEST_ASSERT_TRUE(store->RenameState("Living room", "LIVING ROOM"));
    TEST_ASSERT_EQUAL_STRING("Preset=Night;", Load("LIVING ROOM").c_str());
    TEST_ASSERT_EQUAL_STRING("", Load("Living room").c_str());
}

void RenameState_NoState_Fails()
{
    TEST_ASSERT_FALSE(store->RenameState("Living room", "Bedroom"));
    TEST_ASSERT_FALSE(Exists("State_bedroom.ini"));
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(SaveState_WritesAFileWithTheId);
    RUN_TEST(LoadState_ReturnsWhatWasSaved);
    RUN_TEST(LoadState_NoFile_Fails);
    RUN_TEST(LoadState_FileOfAnotherIdWithTheSameName_Fails);
    RUN_TEST(SaveState_FileName_KeepsOnlySafeCharacters);
    RUN_TEST(SaveState_FileName_IsTruncated);
    RUN_TEST(SaveState_IdWithoutUsableCharacters_Fails);
    RUN_TEST(RemoveState_RemovesTheFile);
    RUN_TEST(RemoveState_FileOfAnotherId_LeavesIt);
    RUN_TEST(RenameState_MovesTheState);
    RUN_TEST(RenameState_SameFileName_KeepsTheFile);
    RUN_TEST(RenameState_NoState_Fails);

    return UNITY_END();
}
