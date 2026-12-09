#include <unity.h>
#include <Filters/ClimateFilter.h>
#include <Manager.h>

#include "../../Mocks/MockStorage.h"

#include <memory>
#include <string>
#include <vector>

namespace
{
    // Records the ids it is given, without keeping the filters alive
    class RecordingBridge final : public IBridge
    {
    public:
        std::vector<std::string> Registered;
        std::vector<std::string> Unregistered;
        std::vector<std::weak_ptr<Filter>> Filters;

        bool RegisterAsDevice(std::weak_ptr<Filter> filter) noexcept override
        {
            Registered.emplace_back(filter.lock()->GetId());
            Filters.push_back(filter);
            return true;
        }

        bool UnregisterAsDevice(std::weak_ptr<Filter> filter) noexcept override
        {
            Unregistered.emplace_back(filter.lock()->GetId());
            return true;
        }
    };

    constexpr char Modules[] =
        "[Module]\nType=PushButton\nAddress=3\nInitialData=8000\n\n"
        "[Module]\nType=Teleruptor\nAddress=5\nInitialData=0008\n";

    // "Lamp bureau" takes a teleruptor input, which accepts only one connection
    constexpr char LampConnections[] = "I0=A3:O1,O0=A5:I1,I1=A5:O1";
    constexpr char Filters[] =
        "[Filter]\nId=Wouter\nType=Switch\nConnections=I0=A3:O0,O0=A5:I0,I1=A5:O0\n\n"
        "[Filter]\nId=Lamp bureau\nType=Light\nConnections=I0=A3:O1,O0=A5:I1,I1=A5:O1\n";

    std::unique_ptr<MockStorage> storage;
    std::unique_ptr<RecordingBridge> bridge;
    std::unique_ptr<Manager> manager;

    std::string ReadFile(std::string_view name)
    {
        std::string content;
        storage->ReadFileInChunks(name, [&](const char* chunk, size_t size) { content.append(chunk, size); return true; });
        return content;
    }
}

void setUp(void)
{
    storage = std::make_unique<MockStorage>();
    storage->AddTestFile("Modules.ini", Modules);
    storage->AddTestFile("Filter.ini", Filters);
    bridge = std::make_unique<RecordingBridge>();
    manager = std::make_unique<Manager>(*storage, *bridge);
    manager->Start();
}

void tearDown(void)
{
    manager.reset();
    bridge.reset();
    storage.reset();
}

void Start_LoadsAndRegistersFilters()
{
    TEST_ASSERT_EQUAL(2, bridge->Registered.size());
}

void RemoveFilter_RemovesItFromFileAndBridge()
{
    TEST_ASSERT_EQUAL(RemoveFilterStatus::NoError, manager->RemoveFilter("Lamp bureau"));

    TEST_ASSERT_EQUAL(1, bridge->Unregistered.size());
    TEST_ASSERT_EQUAL_STRING("Lamp bureau", bridge->Unregistered[0].c_str());

    const std::string file = ReadFile("Filter.ini");
    TEST_ASSERT_TRUE(file.find("Lamp bureau") == std::string::npos);
    TEST_ASSERT_TRUE(file.find("Id=Wouter") != std::string::npos);
}

void RemoveFilter_DisconnectsItsModulePins()
{
    TEST_ASSERT_EQUAL(RemoveFilterStatus::NoError, manager->RemoveFilter("Lamp bureau"));

    // Connecting the same pins again only works when the old connections are gone
    const auto result = manager->CreateFilter("Lamp bureau", "Light", LampConnections);
    TEST_ASSERT_EQUAL(CreateFilterStatus::NoError, result.Status);
}

void CreateFilter_OnPinsInUse_Fails()
{
    // Guards the test above: without removing first, the same pins cannot be connected again
    const auto result = manager->CreateFilter("Other lamp", "Light", LampConnections);
    TEST_ASSERT_EQUAL(CreateFilterStatus::PinConnectionFailed, result.Status);
}

void RemoveFilter_Unknown_ReturnsUnknownFilter()
{
    TEST_ASSERT_EQUAL(RemoveFilterStatus::UnknownFilter, manager->RemoveFilter("Missing"));
    TEST_ASSERT_EQUAL(0, bridge->Unregistered.size());
    TEST_ASSERT_EQUAL_STRING(Filters, ReadFile("Filter.ini").c_str());
}

void RemoveFilter_Twice_SecondIsUnknown()
{
    TEST_ASSERT_EQUAL(RemoveFilterStatus::NoError, manager->RemoveFilter("Wouter"));
    TEST_ASSERT_EQUAL(RemoveFilterStatus::UnknownFilter, manager->RemoveFilter("Wouter"));
}

void RemoveFilter_Last_RemovesFile()
{
    TEST_ASSERT_EQUAL(RemoveFilterStatus::NoError, manager->RemoveFilter("Wouter"));
    TEST_ASSERT_EQUAL(RemoveFilterStatus::NoError, manager->RemoveFilter("Lamp bureau"));

    bool exists = false;
    storage->EnumerateFiles([&](std::string_view name) { exists |= name == "Filter.ini"; return true; });
    TEST_ASSERT_FALSE(exists);
}

void UpdateFilter_SameConnections_TakesOverItsOwnPins()
{
    // Act
    const auto result = manager->UpdateFilter("Lamp bureau", "", "", LampConnections);

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_EQUAL_STRING(Filters, ReadFile("Filter.ini").c_str());
}

void UpdateFilter_NewConnections_RewritesFileAndFreesOldPins()
{
    // Act
    const auto result = manager->UpdateFilter("Lamp bureau", "", "", "I0=A3:O2,O0=A5:I2,I1=A5:O2");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);

    const std::string file = ReadFile("Filter.ini");
    TEST_ASSERT_TRUE(file.find("Id=Lamp bureau\nType=Light\nConnections=I0=A3:O2,O0=A5:I2,I1=A5:O2\n") != std::string::npos);
    TEST_ASSERT_TRUE(file.find("Id=Wouter") != std::string::npos);

    // The teleruptor input it used before is free again
    TEST_ASSERT_EQUAL(CreateFilterStatus::NoError, manager->CreateFilter("Other lamp", "Light", LampConnections).Status);
}

void UpdateFilter_ReRegistersTheFilterWithTheBridge()
{
    // Act
    manager->UpdateFilter("Lamp bureau", "", "", LampConnections);

    // Assert
    TEST_ASSERT_EQUAL(1, bridge->Unregistered.size());
    TEST_ASSERT_EQUAL_STRING("Lamp bureau", bridge->Unregistered[0].c_str());
    TEST_ASSERT_EQUAL(3, bridge->Registered.size());
    TEST_ASSERT_EQUAL_STRING("Lamp bureau", bridge->Registered[2].c_str());
}

void UpdateFilter_Rename_MovesTheFilter()
{
    // Act
    const auto result = manager->UpdateFilter("Lamp bureau", "Lamp keuken", "", LampConnections);

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_EQUAL_STRING("Lamp bureau", bridge->Unregistered[0].c_str());
    TEST_ASSERT_EQUAL_STRING("Lamp keuken", bridge->Registered[2].c_str());

    const std::string file = ReadFile("Filter.ini");
    TEST_ASSERT_TRUE(file.find("Lamp bureau") == std::string::npos);
    TEST_ASSERT_TRUE(file.find("Id=Lamp keuken\nType=Light\n") != std::string::npos);

    TEST_ASSERT_EQUAL(RemoveFilterStatus::UnknownFilter, manager->RemoveFilter("Lamp bureau"));
    TEST_ASSERT_EQUAL(RemoveFilterStatus::NoError, manager->RemoveFilter("Lamp keuken"));
}

void UpdateFilter_ChangeType_StoresTheNewType()
{
    // Act
    const auto result = manager->UpdateFilter("Lamp bureau", "", "Switch", LampConnections);

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_TRUE(ReadFile("Filter.ini").find("Id=Lamp bureau\nType=Switch\n") != std::string::npos);
}

void UpdateFilter_Unknown_ReturnsUnknownFilter()
{
    // Act
    const auto result = manager->UpdateFilter("Missing", "", "", LampConnections);

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::UnknownFilter, result.Status);
    TEST_ASSERT_EQUAL(0, bridge->Unregistered.size());
    TEST_ASSERT_EQUAL_STRING(Filters, ReadFile("Filter.ini").c_str());
}

void UpdateFilter_PinTakenByOtherFilter_KeepsTheExistingFilterConnected()
{
    // Act
    const auto result = manager->UpdateFilter("Lamp bureau", "", "", "I0=A3:O1,O0=A5:I0,I1=A5:O1");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::InvalidReplacement, result.Status);
    TEST_ASSERT_EQUAL(CreateFilterStatus::PinConnectionFailed, result.Replacement.Status);
    TEST_ASSERT_TRUE(result.Replacement.FailedAtMappingIndex.has_value());
    TEST_ASSERT_EQUAL(1, *result.Replacement.FailedAtMappingIndex);
    TEST_ASSERT_EQUAL(0, bridge->Unregistered.size());
    TEST_ASSERT_EQUAL_STRING(Filters, ReadFile("Filter.ini").c_str());

    // Its teleruptor input is still taken, so it was reconnected
    TEST_ASSERT_EQUAL(CreateFilterStatus::PinConnectionFailed, manager->CreateFilter("Other lamp", "Light", LampConnections).Status);
}

void UpdateFilter_RenameOntoOtherFilter_Fails()
{
    // Act
    const auto result = manager->UpdateFilter("Lamp bureau", "Wouter", "", LampConnections);

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::InvalidReplacement, result.Status);
    TEST_ASSERT_EQUAL(CreateFilterStatus::FilterAlreadyExists, result.Replacement.Status);
    TEST_ASSERT_EQUAL_STRING(Filters, ReadFile("Filter.ini").c_str());
    TEST_ASSERT_EQUAL(CreateFilterStatus::PinConnectionFailed, manager->CreateFilter("Other lamp", "Light", LampConnections).Status);
}

void UpdateFilter_UnknownType_Fails()
{
    // Act
    const auto result = manager->UpdateFilter("Lamp bureau", "", "Toaster", LampConnections);

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::InvalidReplacement, result.Status);
    TEST_ASSERT_EQUAL(CreateFilterStatus::UnknownFilterType, result.Replacement.Status);
    TEST_ASSERT_EQUAL_STRING(Filters, ReadFile("Filter.ini").c_str());
}

void DescribeModules_WritesTheDescriptorOfEveryModule()
{
    // Arrange
    std::string description;

    // Act
    const bool completed = manager->DescribeModules([&](std::string_view chunk)
    {
        description.append(chunk);
        return true;
    });

    // Assert
    TEST_ASSERT_TRUE(completed);
    TEST_ASSERT_TRUE(description.rfind("[Module]\nId=A3\nType=PushButton\nAddress=3\nOutput.0=,DigitalValue\n", 0) == 0);
    TEST_ASSERT_TRUE(description.find("Output.7=,DigitalValue\n\n[Module]\nId=A5\nType=Teleruptor\nAddress=5\nInput.0=,DigitalValue\n") != std::string::npos);
    TEST_ASSERT_TRUE(description.find("Output.7=,DigitalValue\n", description.find("Id=A5")) != std::string::npos);
    TEST_ASSERT_TRUE(description.find("Output.8=") == std::string::npos);
}

void DescribeModules_SendsEachModuleAsItsOwnChunk()
{
    // Arrange
    std::vector<std::string> chunks;

    // Act
    manager->DescribeModules([&](std::string_view chunk)
    {
        chunks.emplace_back(chunk);
        return true;
    });

    // Assert
    TEST_ASSERT_EQUAL(3, chunks.size());
    TEST_ASSERT_TRUE(chunks[0].starts_with("[Module]\nId=A3\n"));
    TEST_ASSERT_EQUAL_STRING("\n", chunks[1].c_str());
    TEST_ASSERT_TRUE(chunks[2].starts_with("[Module]\nId=A5\n"));
}

void DescribeModules_SendFails_StopsAndReturnsFalse()
{
    // Arrange
    int calls = 0;

    // Act
    const bool completed = manager->DescribeModules([&](std::string_view)
    {
        calls++;
        return false;
    });

    // Assert
    TEST_ASSERT_FALSE(completed);
    TEST_ASSERT_EQUAL(1, calls);
}

std::string DescribeAllModules(Manager& target)
{
    std::string description;
    target.DescribeModules([&](std::string_view chunk) { description.append(chunk); return true; });
    return description;
}

void UpdateModulePinNames_ShowsInTheDescriptorAndSurvivesARestart()
{
    // Act
    const auto status = manager->UpdateModulePinNames(5, {
        { .Direction = PinDirection::Input, .Index = 0, .Name = "Lamp bureau" },
        { .Direction = PinDirection::Output, .Index = 0, .Name = "Lamp bureau state" },
    });

    // Assert
    TEST_ASSERT_EQUAL(UpdateModuleStatus::NoError, status);
    TEST_ASSERT_TRUE(DescribeAllModules(*manager).find("Address=5\nInput.0=Lamp bureau,DigitalValue\n") != std::string::npos);
    TEST_ASSERT_TRUE(ReadFile("Modules.ini").find("InitialData=0008\nInput.0=Lamp bureau\nOutput.0=Lamp bureau state\n") != std::string::npos);

    Manager restarted(*storage, *bridge);
    restarted.Start();
    TEST_ASSERT_TRUE(DescribeAllModules(restarted).find("Output.0=Lamp bureau state,DigitalValue\n") != std::string::npos);
}

void UpdateModulePinNames_UnknownModule_Fails()
{
    TEST_ASSERT_EQUAL(UpdateModuleStatus::UnknownModule, manager->UpdateModulePinNames(99, {}));
}

constexpr char HeatingConnections[] = "I0=A5:O2,O0=A5:I2";

void CreateFilter_WithSettings_StoresThem()
{
    // Act
    const auto result = manager->CreateFilter("Heating", "HeatingSource", HeatingConnections, "StartDelay:60");

    // Assert
    TEST_ASSERT_EQUAL(CreateFilterStatus::NoError, result.Status);
    TEST_ASSERT_TRUE(ReadFile("Filter.ini").find("Id=Heating\nType=HeatingSource\nConnections=I0=A5:O2,O0=A5:I2\nSettings=StartDelay:60,PumpOverrun:300\n") != std::string::npos);
}

void CreateFilter_InvalidSettings_Fails()
{
    // Act
    const auto result = manager->CreateFilter("Heating", "HeatingSource", HeatingConnections, "StartDelay:soon");

    // Assert
    TEST_ASSERT_EQUAL(CreateFilterStatus::InvalidSettings, result.Status);
    TEST_ASSERT_EQUAL_STRING(Filters, ReadFile("Filter.ini").c_str());

    TEST_ASSERT_EQUAL(CreateFilterStatus::NoError, manager->CreateFilter("Heating", "HeatingSource", HeatingConnections).Status);
}

void UpdateFilter_WithoutSettings_KeepsThem()
{
    // Arrange
    manager->CreateFilter("Heating", "HeatingSource", HeatingConnections, "StartDelay:60");

    // Act
    const auto result = manager->UpdateFilter("Heating", "", "", "I0=A5:O3,O0=A5:I3");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_TRUE(ReadFile("Filter.ini").find("Connections=I0=A5:O3,O0=A5:I3\nSettings=StartDelay:60,PumpOverrun:300\n") != std::string::npos);
}

void UpdateFilter_WithSettings_StartsFromTheDefaults()
{
    // Arrange
    manager->CreateFilter("Heating", "HeatingSource", HeatingConnections, "StartDelay:60");

    // Act
    const auto result = manager->UpdateFilter("Heating", "", "", HeatingConnections, "PumpOverrun:30");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_TRUE(ReadFile("Filter.ini").find("Settings=StartDelay:120,PumpOverrun:30\n") != std::string::npos);
}

void UpdateFilter_InvalidSettings_KeepsTheFilterAsItWas()
{
    // Arrange
    manager->CreateFilter("Heating", "HeatingSource", HeatingConnections, "StartDelay:60");
    const std::string before = ReadFile("Filter.ini");

    // Act
    const auto result = manager->UpdateFilter("Heating", "", "", HeatingConnections, "StartDelay:5000");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::InvalidReplacement, result.Status);
    TEST_ASSERT_EQUAL(CreateFilterStatus::InvalidSettings, result.Replacement.Status);
    TEST_ASSERT_EQUAL_STRING(before.c_str(), ReadFile("Filter.ini").c_str());
}

void Start_InvalidSettingsInTheFile_FallsBackToTheDefaults()
{
    // Arrange
    storage->WriteFile("Filter.ini", "[Filter]\nId=Heating\nType=HeatingSource\nConnections=I0=A5:O2,O0=A5:I2\nSettings=StartDelay:soon\n");

    // Act
    Manager restarted(*storage, *bridge);
    restarted.Start();

    // Assert
    TEST_ASSERT_EQUAL(RemoveFilterStatus::NoError, restarted.RemoveFilter("Heating"));
}

constexpr char RoomConnections[] = "I1=A3:O2,O0=A5:I3";

std::shared_ptr<ClimateFilter> RegisteredClimate(std::string_view id)
{
    for (auto it = bridge->Filters.rbegin(); it != bridge->Filters.rend(); ++it)
    {
        if (const auto filter = it->lock(); filter && filter->GetId() == id)
            return std::static_pointer_cast<ClimateFilter>(filter);
    }

    return nullptr;
}

bool Exists(std::string_view fileName)
{
    return storage->ReadFileInChunks(fileName, [](const char*, size_t) { return true; });
}

void Start_RestoresTheClimateState()
{
    // Arrange
    manager->CreateFilter("Room", "Climate", RoomConnections);
    RegisteredClimate("Room")->SetMode(ClimateMode::Off);
    manager.reset();

    // Act
    Manager restarted(*storage, *bridge);
    restarted.Start();

    // Assert
    TEST_ASSERT_EQUAL(ClimateMode::Off, RegisteredClimate("Room")->GetMode());
}

void UpdateFilter_KeepsTheClimateState()
{
    // Arrange
    manager->CreateFilter("Room", "Climate", RoomConnections);
    RegisteredClimate("Room")->SetPreset(ClimatePreset::Night);

    // Act
    const auto result = manager->UpdateFilter("Room", "", "", RoomConnections, "NightTemperature:16");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_EQUAL(ClimatePreset::Night, RegisteredClimate("Room")->GetPreset());
}

void UpdateFilter_Rename_MovesTheClimateState()
{
    // Arrange
    manager->CreateFilter("Room", "Climate", RoomConnections);
    RegisteredClimate("Room")->SetPreset(ClimatePreset::Night);

    // Act
    const auto result = manager->UpdateFilter("Room", "Bedroom", "", RoomConnections);

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_EQUAL(ClimatePreset::Night, RegisteredClimate("Bedroom")->GetPreset());
    TEST_ASSERT_FALSE(Exists("State_room.ini"));
    TEST_ASSERT_TRUE(Exists("State_bedroom.ini"));
}

void UpdateFilter_FailedRename_KeepsTheClimateState()
{
    // Arrange
    manager->CreateFilter("Room", "Climate", RoomConnections);
    RegisteredClimate("Room")->SetPreset(ClimatePreset::Night);

    // Act
    const auto result = manager->UpdateFilter("Room", "Bedroom", "", "I1=A3:O2,O0=A9:I3");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::InvalidReplacement, result.Status);
    TEST_ASSERT_TRUE(Exists("State_room.ini"));
    TEST_ASSERT_FALSE(Exists("State_bedroom.ini"));
}

void UpdateFilter_RenameOntoAnotherClimate_LeavesItsState()
{
    // Arrange
    manager->CreateFilter("Room", "Climate", RoomConnections);
    manager->CreateFilter("Bedroom", "Climate", "I1=A3:O3,O0=A5:I4");
    RegisteredClimate("Room")->SetPreset(ClimatePreset::Night);
    RegisteredClimate("Bedroom")->SetMode(ClimateMode::Off);

    // Act
    const auto result = manager->UpdateFilter("Room", "Bedroom", "", RoomConnections);

    // Assert
    TEST_ASSERT_NOT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_TRUE(ReadFile("State_bedroom.ini").find("Mode=Off") != std::string::npos);
    TEST_ASSERT_TRUE(ReadFile("State_room.ini").find("Preset=Night") != std::string::npos);
}

void UpdateFilter_ChangeType_RemovesTheClimateState()
{
    // Arrange
    manager->CreateFilter("Room", "Climate", RoomConnections);
    RegisteredClimate("Room")->SetPreset(ClimatePreset::Night);

    // Act
    const auto result = manager->UpdateFilter("Room", "", "DigitalPassthrough", "I0=A3:O2,O0=A5:I3");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_FALSE(Exists("State_room.ini"));
}

void RemoveFilter_RemovesTheClimateState()
{
    // Arrange
    manager->CreateFilter("Room", "Climate", RoomConnections);
    RegisteredClimate("Room")->SetPreset(ClimatePreset::Night);

    // Act
    manager->RemoveFilter("Room");

    // Assert
    TEST_ASSERT_FALSE(Exists("State_room.ini"));
}

void ForgetModule_RemovesTheClimateState()
{
    // Arrange
    manager->CreateFilter("Room", "Climate", RoomConnections);
    RegisteredClimate("Room")->SetPreset(ClimatePreset::Night);

    // Act
    manager->ForgetModule(5);

    // Assert
    TEST_ASSERT_FALSE(Exists("State_room.ini"));
}

int main(int argc, char** argv)
{
    UNITY_BEGIN();

    RUN_TEST(Start_RestoresTheClimateState);
    RUN_TEST(UpdateFilter_KeepsTheClimateState);
    RUN_TEST(UpdateFilter_Rename_MovesTheClimateState);
    RUN_TEST(UpdateFilter_FailedRename_KeepsTheClimateState);
    RUN_TEST(UpdateFilter_RenameOntoAnotherClimate_LeavesItsState);
    RUN_TEST(UpdateFilter_ChangeType_RemovesTheClimateState);
    RUN_TEST(RemoveFilter_RemovesTheClimateState);
    RUN_TEST(ForgetModule_RemovesTheClimateState);

    RUN_TEST(CreateFilter_WithSettings_StoresThem);
    RUN_TEST(CreateFilter_InvalidSettings_Fails);
    RUN_TEST(UpdateFilter_WithoutSettings_KeepsThem);
    RUN_TEST(UpdateFilter_WithSettings_StartsFromTheDefaults);
    RUN_TEST(UpdateFilter_InvalidSettings_KeepsTheFilterAsItWas);
    RUN_TEST(Start_InvalidSettingsInTheFile_FallsBackToTheDefaults);

    RUN_TEST(UpdateModulePinNames_ShowsInTheDescriptorAndSurvivesARestart);
    RUN_TEST(UpdateModulePinNames_UnknownModule_Fails);

    RUN_TEST(UpdateFilter_SameConnections_TakesOverItsOwnPins);
    RUN_TEST(UpdateFilter_NewConnections_RewritesFileAndFreesOldPins);
    RUN_TEST(UpdateFilter_ReRegistersTheFilterWithTheBridge);
    RUN_TEST(UpdateFilter_Rename_MovesTheFilter);
    RUN_TEST(UpdateFilter_ChangeType_StoresTheNewType);
    RUN_TEST(UpdateFilter_Unknown_ReturnsUnknownFilter);
    RUN_TEST(UpdateFilter_PinTakenByOtherFilter_KeepsTheExistingFilterConnected);
    RUN_TEST(UpdateFilter_RenameOntoOtherFilter_Fails);
    RUN_TEST(UpdateFilter_UnknownType_Fails);
    RUN_TEST(DescribeModules_WritesTheDescriptorOfEveryModule);
    RUN_TEST(DescribeModules_SendsEachModuleAsItsOwnChunk);
    RUN_TEST(DescribeModules_SendFails_StopsAndReturnsFalse);

    RUN_TEST(Start_LoadsAndRegistersFilters);
    RUN_TEST(RemoveFilter_RemovesItFromFileAndBridge);
    RUN_TEST(RemoveFilter_DisconnectsItsModulePins);
    RUN_TEST(CreateFilter_OnPinsInUse_Fails);
    RUN_TEST(RemoveFilter_Unknown_ReturnsUnknownFilter);
    RUN_TEST(RemoveFilter_Twice_SecondIsUnknown);
    RUN_TEST(RemoveFilter_Last_RemovesFile);

    return UNITY_END();
}
