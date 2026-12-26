#include <unity.h>
#include <Filters/ClimateFilter.h>
#include <Filters/DimmerFilter.h>
#include <Filters/LightFilter.h>
#include <Filters/ShutterFilter.h>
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

    constexpr char LampId[] = "0000000b";
    constexpr char LampConnections[] = "I0=A3:O1,O0=A5:I1,I1=A5:O1";
    constexpr char Filters[] =
        "[Filter]\nId=0000000a\nName=Wouter\nType=Switch\nConnections=I0=A3:O0,O0=A5:I0,I1=A5:O0\n\n"
        "[Filter]\nId=0000000b\nName=Lamp bureau\nType=Light\nConnections=I0=A3:O1,O0=A5:I1,I1=A5:O1\n";

    std::unique_ptr<MockStorage> storage;
    std::unique_ptr<RecordingBridge> bridge;
    std::unique_ptr<Manager> manager;

    std::string ReadFile(std::string_view name)
    {
        std::string content;
        storage->ReadFileInChunks(name, [&](const char* chunk, size_t size) { content.append(chunk, size); return true; });
        return content;
    }

    bool Contains(std::string_view text, std::string_view part)
    {
        return text.find(part) != std::string_view::npos;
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

std::shared_ptr<Filter> RegisteredFilter(std::string_view id)
{
    for (auto it = bridge->Filters.rbegin(); it != bridge->Filters.rend(); ++it)
    {
        if (const auto filter = it->lock(); filter && filter->GetId() == id)
            return filter;
    }

    return nullptr;
}

std::shared_ptr<Pin> ControlledPin(std::string_view id)
{
    const auto light = std::static_pointer_cast<LightFilter>(RegisteredFilter(id));
    return light->GetControlOutputPin().lock()->GetConnectedPins().at(0).lock();
}

void Start_LoadsTheNames()
{
    TEST_ASSERT_EQUAL_STRING("Lamp bureau", RegisteredFilter(LampId)->GetName().c_str());
}

void CreateFilter_GeneratesAnId()
{
    // Act
    const auto result = manager->CreateFilter("Hall", "Light", "I0=A3:O2,O0=A5:I2,I1=A5:O2");

    // Assert
    TEST_ASSERT_EQUAL(CreateFilterStatus::NoError, result.Status);
    TEST_ASSERT_EQUAL(8, result.Id.length());
    TEST_ASSERT_TRUE(Contains(ReadFile("Filter.ini"), "Id=" + result.Id + "\nName=Hall\nType=Light\n"));
    TEST_ASSERT_EQUAL_STRING(result.Id.c_str(), bridge->Registered.back().c_str());
}

void CreateFilter_SameNameAsAnother_GetsItsOwnId()
{
    // Act
    const auto result = manager->CreateFilter("Lamp bureau", "Light", "I0=A3:O2,O0=A5:I2,I1=A5:O2");

    // Assert
    TEST_ASSERT_EQUAL(CreateFilterStatus::NoError, result.Status);
    TEST_ASSERT_TRUE(result.Id != LampId);
}

void CreateFilter_InvalidName_Fails()
{
    TEST_ASSERT_EQUAL(CreateFilterStatus::InvalidName, manager->CreateFilter("", "Light", "I0=A3:O2,O0=A5:I2,I1=A5:O2").Status);
    TEST_ASSERT_EQUAL(CreateFilterStatus::InvalidName, manager->CreateFilter("Hall\nType=Switch", "Light", "I0=A3:O2,O0=A5:I2,I1=A5:O2").Status);
    TEST_ASSERT_EQUAL(CreateFilterStatus::InvalidName, manager->CreateFilter(std::string(65, 'x'), "Light", "I0=A3:O2,O0=A5:I2,I1=A5:O2").Status);
    TEST_ASSERT_EQUAL_STRING(Filters, ReadFile("Filter.ini").c_str());
}

void RemoveFilter_RemovesItFromFileAndBridge()
{
    TEST_ASSERT_EQUAL(RemoveFilterStatus::NoError, manager->RemoveFilter(LampId));

    TEST_ASSERT_EQUAL(1, bridge->Unregistered.size());
    TEST_ASSERT_EQUAL_STRING(LampId, bridge->Unregistered[0].c_str());

    const std::string file = ReadFile("Filter.ini");
    TEST_ASSERT_FALSE(Contains(file, "Lamp bureau"));
    TEST_ASSERT_TRUE(Contains(file, "Name=Wouter"));
}

void RemoveFilter_DisconnectsItsModulePins()
{
    const auto teleruptor = ControlledPin(LampId);
    TEST_ASSERT_TRUE(teleruptor->IsConnected());

    TEST_ASSERT_EQUAL(RemoveFilterStatus::NoError, manager->RemoveFilter(LampId));

    TEST_ASSERT_FALSE(teleruptor->IsConnected());
}

void CreateFilter_SameWireTwice_Fails()
{
    const auto result = manager->CreateFilter("Hall", "Light", "I0=A3:O2,I0=A3:O2,O0=A5:I2");

    TEST_ASSERT_EQUAL(CreateFilterStatus::PinConnectionFailed, result.Status);
    TEST_ASSERT_EQUAL(1, *result.FailedAtMappingIndex);
}

void CreateFilter_OnModuleInputInUse_IsOnWhileAnyFilterIsOn()
{
    // Arrange
    const auto first = manager->CreateFilter("First", "Light", "O0=A5:I2");
    const auto second = manager->CreateFilter("Second", "Light", "O0=A5:I2");
    TEST_ASSERT_EQUAL(CreateFilterStatus::NoError, second.Status);
    const auto light1 = std::static_pointer_cast<LightFilter>(RegisteredFilter(first.Id));
    const auto light2 = std::static_pointer_cast<LightFilter>(RegisteredFilter(second.Id));
    const auto teleruptor = ControlledPin(first.Id);
    TEST_ASSERT_TRUE(teleruptor == ControlledPin(second.Id));

    // Act & Assert
    light1->SetState(DigitalValue(true));
    light2->SetState(DigitalValue(true));
    light1->SetState(DigitalValue(false));
    TEST_ASSERT_TRUE(teleruptor->GetStateAs<DigitalValue>());

    light2->SetState(DigitalValue(false));
    TEST_ASSERT_FALSE(teleruptor->GetStateAs<DigitalValue>());
}

void RemoveFilter_Unknown_ReturnsUnknownFilter()
{
    TEST_ASSERT_EQUAL(RemoveFilterStatus::UnknownFilter, manager->RemoveFilter("Lamp bureau"));
    TEST_ASSERT_EQUAL(0, bridge->Unregistered.size());
    TEST_ASSERT_EQUAL_STRING(Filters, ReadFile("Filter.ini").c_str());
}

void RemoveFilter_Twice_SecondIsUnknown()
{
    TEST_ASSERT_EQUAL(RemoveFilterStatus::NoError, manager->RemoveFilter("0000000a"));
    TEST_ASSERT_EQUAL(RemoveFilterStatus::UnknownFilter, manager->RemoveFilter("0000000a"));
}

void RemoveFilter_Last_RemovesFile()
{
    TEST_ASSERT_EQUAL(RemoveFilterStatus::NoError, manager->RemoveFilter("0000000a"));
    TEST_ASSERT_EQUAL(RemoveFilterStatus::NoError, manager->RemoveFilter(LampId));

    bool exists = false;
    storage->EnumerateFiles([&](std::string_view name) { exists |= name == "Filter.ini"; return true; });
    TEST_ASSERT_FALSE(exists);
}

void UpdateFilter_SameConnections_TakesOverItsOwnPins()
{
    // Act
    const auto result = manager->UpdateFilter(LampId, "", "", LampConnections);

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    const std::string expected = std::string(Filters) + "Settings=OnDuration:0\n"; // Stored without settings before
    TEST_ASSERT_EQUAL_STRING(expected.c_str(), ReadFile("Filter.ini").c_str());
}

void UpdateFilter_NewConnections_RewritesFileAndFreesOldPins()
{
    // Arrange
    const auto oldTeleruptor = ControlledPin(LampId);

    // Act
    const auto result = manager->UpdateFilter(LampId, "", "", "I0=A3:O2,O0=A5:I2,I1=A5:O2");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);

    const std::string file = ReadFile("Filter.ini");
    TEST_ASSERT_TRUE(Contains(file, "Id=0000000b\nName=Lamp bureau\nType=Light\nConnections=I0=A3:O2,O0=A5:I2,I1=A5:O2\n"));
    TEST_ASSERT_TRUE(Contains(file, "Name=Wouter"));

    TEST_ASSERT_FALSE(oldTeleruptor->IsConnected());
    TEST_ASSERT_TRUE(ControlledPin(LampId) != oldTeleruptor);
}

void UpdateFilter_RegistersTheFilterAgainUnderTheSameId()
{
    // Act
    manager->UpdateFilter(LampId, "", "", LampConnections);

    // Assert
    TEST_ASSERT_EQUAL(0, bridge->Unregistered.size());
    TEST_ASSERT_EQUAL(3, bridge->Registered.size());
    TEST_ASSERT_EQUAL_STRING(LampId, bridge->Registered[2].c_str());
}

void UpdateFilter_Rename_KeepsTheId()
{
    // Act
    const auto result = manager->UpdateFilter(LampId, "Lamp keuken", "", LampConnections);

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_EQUAL(0, bridge->Unregistered.size());
    TEST_ASSERT_EQUAL_STRING(LampId, bridge->Registered.back().c_str());
    TEST_ASSERT_EQUAL_STRING("Lamp keuken", RegisteredFilter(LampId)->GetName().c_str());
    TEST_ASSERT_TRUE(Contains(ReadFile("Filter.ini"), "Id=0000000b\nName=Lamp keuken\nType=Light\n"));
}

void UpdateFilter_SameType_Succeeds()
{
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, manager->UpdateFilter(LampId, "", "Light", LampConnections).Status);
}

void UpdateFilter_OtherType_Fails()
{
    // Act
    const auto result = manager->UpdateFilter(LampId, "", "Switch", LampConnections);

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::TypeMismatch, result.Status);
    TEST_ASSERT_EQUAL(2, bridge->Registered.size());
    TEST_ASSERT_EQUAL_STRING(Filters, ReadFile("Filter.ini").c_str());
    TEST_ASSERT_TRUE(ControlledPin(LampId)->IsConnected());
}

void UpdateFilter_InvalidName_Fails()
{
    // Act
    const auto result = manager->UpdateFilter(LampId, "Lamp\nbureau", "", LampConnections);

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::InvalidReplacement, result.Status);
    TEST_ASSERT_EQUAL(CreateFilterStatus::InvalidName, result.Replacement.Status);
    TEST_ASSERT_EQUAL_STRING(Filters, ReadFile("Filter.ini").c_str());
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

void UpdateFilter_ConnectionFails_KeepsTheExistingFilterConnected()
{
    // Arrange
    const auto teleruptor = ControlledPin(LampId);

    // Act: the same wire twice
    const auto result = manager->UpdateFilter(LampId, "", "", "I0=A3:O1,I0=A3:O1,O0=A5:I0");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::InvalidReplacement, result.Status);
    TEST_ASSERT_EQUAL(CreateFilterStatus::PinConnectionFailed, result.Replacement.Status);
    TEST_ASSERT_TRUE(result.Replacement.FailedAtMappingIndex.has_value());
    TEST_ASSERT_EQUAL(1, *result.Replacement.FailedAtMappingIndex);
    TEST_ASSERT_EQUAL(0, bridge->Unregistered.size());
    TEST_ASSERT_EQUAL_STRING(Filters, ReadFile("Filter.ini").c_str());

    TEST_ASSERT_TRUE(ControlledPin(LampId) == teleruptor);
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
    TEST_ASSERT_TRUE(description.rfind("[Module]\nId=A3\nType=PushButton\nAddress=3\nName=\nOutput.0=,DigitalValue\n", 0) == 0);
    TEST_ASSERT_TRUE(description.find("Output.7=,DigitalValue\n\n[Module]\nId=A5\nType=Teleruptor\nAddress=5\nName=\nInput.0=,DigitalValue\n") != std::string::npos);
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

void UpdateModule_ShowsInTheDescriptorAndSurvivesARestart()
{
    // Act
    const auto status = manager->UpdateModule(5, std::nullopt, {
        { .Direction = PinDirection::Input, .Index = 0, .Name = "Lamp bureau" },
        { .Direction = PinDirection::Output, .Index = 0, .Name = "Lamp bureau state" },
    });

    // Assert
    TEST_ASSERT_EQUAL(UpdateModuleStatus::NoError, status);
    TEST_ASSERT_TRUE(DescribeAllModules(*manager).find("Address=5\nName=\nInput.0=Lamp bureau,DigitalValue\n") != std::string::npos);
    TEST_ASSERT_TRUE(ReadFile("Modules.ini").find("InitialData=0008\nInput.0=Lamp bureau\nOutput.0=Lamp bureau state\n") != std::string::npos);

    Manager restarted(*storage, *bridge);
    restarted.Start();
    TEST_ASSERT_TRUE(DescribeAllModules(restarted).find("Output.0=Lamp bureau state,DigitalValue\n") != std::string::npos);
}

void UpdateModule_ModuleName_ShowsInTheDescriptorAndSurvivesARestart()
{
    // Act
    const auto status = manager->UpdateModule(5, "Fuse box", {});

    // Assert
    TEST_ASSERT_EQUAL(UpdateModuleStatus::NoError, status);
    TEST_ASSERT_TRUE(Contains(DescribeAllModules(*manager), "Id=A5\nType=Teleruptor\nAddress=5\nName=Fuse box\nInput.0="));

    Manager restarted(*storage, *bridge);
    restarted.Start();
    TEST_ASSERT_TRUE(Contains(DescribeAllModules(restarted), "Address=5\nName=Fuse box\n"));
}

void UpdateModule_UnknownModule_Fails()
{
    TEST_ASSERT_EQUAL(UpdateModuleStatus::UnknownModule, manager->UpdateModule(99, std::nullopt, {}));
}

constexpr char HeatingConnections[] = "I0=A5:O2,O0=A5:I2";

void CreateFilter_WithSettings_StoresThem()
{
    // Act
    const auto result = manager->CreateFilter("Heating", "HeatingSource", HeatingConnections, "StartDelay:60");

    // Assert
    TEST_ASSERT_EQUAL(CreateFilterStatus::NoError, result.Status);
    TEST_ASSERT_TRUE(Contains(ReadFile("Filter.ini"), "Name=Heating\nType=HeatingSource\nConnections=I0=A5:O2,O0=A5:I2\nSettings=StartDelay:60,PumpOverrun:300\n"));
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
    const auto heating = manager->CreateFilter("Heating", "HeatingSource", HeatingConnections, "StartDelay:60");

    // Act
    const auto result = manager->UpdateFilter(heating.Id, "", "", "I0=A5:O3,O0=A5:I3");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_TRUE(Contains(ReadFile("Filter.ini"), "Connections=I0=A5:O3,O0=A5:I3\nSettings=StartDelay:60,PumpOverrun:300\n"));
}

void UpdateFilter_WithSettings_StartsFromTheDefaults()
{
    // Arrange
    const auto heating = manager->CreateFilter("Heating", "HeatingSource", HeatingConnections, "StartDelay:60");

    // Act
    const auto result = manager->UpdateFilter(heating.Id, "", "", HeatingConnections, "PumpOverrun:30");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_TRUE(Contains(ReadFile("Filter.ini"), "Settings=StartDelay:120,PumpOverrun:30\n"));
}

void UpdateFilter_InvalidSettings_KeepsTheFilterAsItWas()
{
    // Arrange
    const auto heating = manager->CreateFilter("Heating", "HeatingSource", HeatingConnections, "StartDelay:60");
    const std::string before = ReadFile("Filter.ini");

    // Act
    const auto result = manager->UpdateFilter(heating.Id, "", "", HeatingConnections, "StartDelay:5000");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::InvalidReplacement, result.Status);
    TEST_ASSERT_EQUAL(CreateFilterStatus::InvalidSettings, result.Replacement.Status);
    TEST_ASSERT_EQUAL_STRING(before.c_str(), ReadFile("Filter.ini").c_str());
}

void Start_InvalidSettingsInTheFile_FallsBackToTheDefaults()
{
    // Arrange
    storage->WriteFile("Filter.ini", "[Filter]\nId=0000000c\nName=Heating\nType=HeatingSource\nConnections=I0=A5:O2,O0=A5:I2\nSettings=StartDelay:soon\n");

    // Act
    Manager restarted(*storage, *bridge);
    restarted.Start();

    // Assert
    TEST_ASSERT_EQUAL(RemoveFilterStatus::NoError, restarted.RemoveFilter("0000000c"));
}

constexpr char RoomConnections[] = "I1=A3:O2,O0=A5:I3";

std::shared_ptr<ClimateFilter> RegisteredClimate(std::string_view id)
{
    return std::static_pointer_cast<ClimateFilter>(RegisteredFilter(id));
}

bool StateExists(std::string_view id)
{
    return storage->ReadFileInChunks("State_" + std::string(id) + ".ini", [](const char*, size_t) { return true; });
}

void Start_RestoresTheClimateState()
{
    // Arrange
    const auto room = manager->CreateFilter("Room", "Climate", RoomConnections);
    RegisteredClimate(room.Id)->SetMode(ClimateMode::Off);
    manager.reset();

    // Act
    Manager restarted(*storage, *bridge);
    restarted.Start();

    // Assert
    TEST_ASSERT_EQUAL(ClimateMode::Off, RegisteredClimate(room.Id)->GetMode());
}

std::shared_ptr<LightFilter> RegisteredLight(std::string_view id)
{
    return std::static_pointer_cast<LightFilter>(RegisteredFilter(id));
}

void SettingThatNoLongerExists_IsDroppedWithTheNextUpdate()
{
    // Arrange: a switch had a timer before
    constexpr char SwitchId[] = "0000000c";
    constexpr char Connections[] = "I0=A3:O2,O0=A5:I2";
    const std::string withoutSettings = std::string("[Filter]\nId=0000000c\nName=Tree\nType=Switch\nConnections=") + Connections + "\n";
    manager.reset();
    storage->WriteFile("Filter.ini", withoutSettings + "Settings=OnDuration:5\n");

    // Act & Assert: it still loads
    Manager restarted(*storage, *bridge);
    restarted.Start();
    TEST_ASSERT_NOT_NULL(RegisteredFilter(SwitchId).get());

    // Act & Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, restarted.UpdateFilter(SwitchId, "", "", Connections).Status);
    TEST_ASSERT_EQUAL_STRING(withoutSettings.c_str(), ReadFile("Filter.ini").c_str());
}

void RunningTimer_SurvivesAnUpdateAndARestart()
{
    // Arrange: a light without feedback, with its timer running
    constexpr char Connections[] = "I2=A3:O2,O0=A5:I2";
    const auto isOn = [](std::string_view id) -> bool
    {
        return RegisteredLight(id)->GetControlOutputPin().lock()->GetStateAs<DigitalValue>();
    };
    const auto hall = manager->CreateFilter("Hall", "Light", Connections, "OnDuration:60");
    TEST_ASSERT_EQUAL(CreateFilterStatus::NoError, hall.Status);
    RegisteredLight(hall.Id)->GetOnInputPin().lock()->SetState(DigitalValue(true));
    RegisteredLight(hall.Id)->GetOnInputPin().lock()->SetState(DigitalValue(false));
    for (auto i = 0; i < LightFilter::SaveDelayIn100Ms; i++)
        manager->Every100Ms();
    TEST_ASSERT_TRUE(StateExists(hall.Id));

    // Act & Assert: the timer continues
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, manager->UpdateFilter(hall.Id, "Corridor", "", Connections).Status);
    manager->Every100Ms();
    TEST_ASSERT_TRUE(isOn(hall.Id));

    // Act & Assert: so does the filter after a restart, until the time is over
    manager.reset();
    Manager restarted(*storage, *bridge);
    restarted.Start();
    restarted.Every100Ms();
    TEST_ASSERT_TRUE(isOn(hall.Id));
    for (auto i = 0; i < 600; i++)
        restarted.Every100Ms();
    TEST_ASSERT_FALSE(isOn(hall.Id));

    // Act & Assert: nothing stays behind
    TEST_ASSERT_EQUAL(RemoveFilterStatus::NoError, restarted.RemoveFilter(hall.Id));
    TEST_ASSERT_FALSE(StateExists(hall.Id));
}

void Start_ClimateFilterBeforeOthers_RestoresItsState()
{
    // Arrange
    manager.reset();
    storage->WriteFile("State_0000000c.ini", "[State]\nMode=Off\n");
    storage->WriteFile("Filter.ini",
        std::string("[Filter]\nId=0000000c\nName=Room\nType=Climate\nConnections=") + RoomConnections + "\n\n" + Filters);

    // Act
    Manager restarted(*storage, *bridge);
    restarted.Start();

    // Assert
    TEST_ASSERT_EQUAL(ClimateMode::Off, RegisteredClimate("0000000c")->GetMode());
    TEST_ASSERT_NOT_NULL(RegisteredFilter(LampId).get());
}

void UpdateFilter_KeepsTheClimateState()
{
    // Arrange
    const auto room = manager->CreateFilter("Room", "Climate", RoomConnections);
    RegisteredClimate(room.Id)->SetPreset(ClimatePreset::Night);

    // Act
    const auto result = manager->UpdateFilter(room.Id, "Bedroom", "", RoomConnections, "NightTemperature:16");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_EQUAL(ClimatePreset::Night, RegisteredClimate(room.Id)->GetPreset());
}

void RemoveFilter_RemovesTheClimateState()
{
    // Arrange
    const auto room = manager->CreateFilter("Room", "Climate", RoomConnections);
    RegisteredClimate(room.Id)->SetPreset(ClimatePreset::Night);

    // Act
    manager->RemoveFilter(room.Id);

    // Assert
    TEST_ASSERT_FALSE(StateExists(room.Id));
}

void ForgetModule_RemovesTheClimateState()
{
    // Arrange
    const auto room = manager->CreateFilter("Room", "Climate", RoomConnections);
    RegisteredClimate(room.Id)->SetPreset(ClimatePreset::Night);

    // Act
    manager->ForgetModule(5);

    // Assert
    TEST_ASSERT_FALSE(StateExists(room.Id));
}

void CreateFilter_SeveralButtonsOnOneInput_EachButtonToggles()
{
    // Arrange
    constexpr char Connections[] = "I0=A3:O2,I0=A3:O3,O0=A5:I2";
    const auto hall = manager->CreateFilter("Hall", "Light", Connections);
    TEST_ASSERT_EQUAL(CreateFilterStatus::NoError, hall.Status);
    TEST_ASSERT_TRUE(Contains(ReadFile("Filter.ini"), std::string("Connections=") + Connections + "\n"));

    // Act: load the stored filter again
    RecordingBridge otherBridge;
    Manager restarted(*storage, otherBridge);
    restarted.Start();

    // Assert
    std::shared_ptr<LightFilter> light;
    for (const auto& filter : otherBridge.Filters)
    {
        if (filter.lock()->GetId() == hall.Id)
            light = std::static_pointer_cast<LightFilter>(filter.lock());
    }
    TEST_ASSERT_NOT_NULL(light.get());
    const auto buttons = light->GetToggleInputPin().lock()->GetConnectedPins();
    TEST_ASSERT_EQUAL(2, buttons.size());

    for (const bool expected : { true, false })
    {
        const auto button = buttons[expected ? 0 : 1].lock();
        button->SetState(DigitalValue(true));
        button->SetState(DigitalValue(false));
        TEST_ASSERT_EQUAL(expected, static_cast<bool>(light->GetControlOutputPin().lock()->GetStateAs<DigitalValue>()));
    }
}

void UpdateFilter_SeveralButtons_Fails_KeepsEveryButtonConnected()
{
    // Arrange
    const auto hall = manager->CreateFilter("Hall", "Light", "I0=A3:O2,I0=A3:O3,O0=A5:I2");
    const auto light = std::static_pointer_cast<LightFilter>(bridge->Filters.back().lock());

    // Act: the same wire twice
    const auto result = manager->UpdateFilter(hall.Id, "", "", "I0=A3:O2,O0=A5:I2,O0=A5:I2");

    // Assert
    TEST_ASSERT_TRUE(result.Status != UpdateFilterStatus::NoError);
    TEST_ASSERT_EQUAL(2, light->GetToggleInputPin().lock()->GetConnectedPins().size());
}

void UpdateFilter_OneButtonLess_FreesOnlyThatButton()
{
    // Arrange
    const auto hall = manager->CreateFilter("Hall", "Light", "I0=A3:O2,I0=A3:O3,O0=A5:I2");

    // Act
    const auto result = manager->UpdateFilter(hall.Id, "", "", "I0=A3:O3,O0=A5:I2");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    const auto light = std::static_pointer_cast<LightFilter>(bridge->Filters.back().lock());
    TEST_ASSERT_EQUAL(1, light->GetToggleInputPin().lock()->GetConnectedPins().size());
}

std::shared_ptr<Pin> OutputPin(std::string_view id, size_t index)
{
    return RegisteredFilter(id)->GetPin(PinDirection::Output, index).lock();
}

void UpdateFilter_LightThatIsOn_StaysOn()
{
    // Arrange
    const auto hall = manager->CreateFilter("Hall", "Light", "I0=A3:O2,O0=A5:I2");
    const auto relay = ControlledPin(hall.Id);
    RegisteredLight(hall.Id)->SetState(DigitalValue(true));

    // Act: another button, a new name and other settings
    const auto result = manager->UpdateFilter(hall.Id, "Kitchen", "", "I0=A3:O2,I0=A3:O3,O0=A5:I2", "OnDuration:60");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_TRUE(relay->GetStateAs<DigitalValue>());

    const auto button = RegisteredLight(hall.Id)->GetToggleInputPin().lock()->GetConnectedPins().at(1).lock();
    button->SetState(DigitalValue(true));
    TEST_ASSERT_FALSE(relay->GetStateAs<DigitalValue>());
}

void UpdateFilter_LightThatIsOn_FeedbackWireRemoved_StaysOn()
{
    // Arrange
    const auto hall = manager->CreateFilter("Hall", "Light", "I0=A3:O2,O0=A5:I2,I1=A5:O2");
    const auto relay = ControlledPin(hall.Id);
    RegisteredLight(hall.Id)->SetState(DigitalValue(true));
    RegisteredLight(hall.Id)->GetFeedbackInputPin().lock()->GetConnectedPins().at(0).lock()->SetState(DigitalValue(true));

    // Act
    const auto result = manager->UpdateFilter(hall.Id, "", "", "I0=A3:O2,O0=A5:I2");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_TRUE(relay->GetStateAs<DigitalValue>());
}

void UpdateFilter_LightThatIsOn_MovedToAnotherRelay_SwitchesTheOldOneOff()
{
    // Arrange
    const auto hall = manager->CreateFilter("Hall", "Light", "I0=A3:O2,O0=A5:I2");
    const auto oldRelay = ControlledPin(hall.Id);
    RegisteredLight(hall.Id)->SetState(DigitalValue(true));

    // Act
    const auto result = manager->UpdateFilter(hall.Id, "", "", "I0=A3:O2,O0=A5:I3");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_FALSE(oldRelay->GetStateAs<DigitalValue>());
    TEST_ASSERT_FALSE(oldRelay->IsConnected());
    TEST_ASSERT_TRUE(ControlledPin(hall.Id)->GetStateAs<DigitalValue>());
}

void UpdateFilter_DimmerThatIsOn_KeepsItsLevel()
{
    // Arrange
    storage->WriteFile("Modules.ini", std::string(Modules) + "\n[Module]\nType=Dimmer\nAddress=4\nInitialData=0010\n");
    Manager restarted(*storage, *bridge);
    restarted.Start();
    const auto spots = restarted.CreateFilter("Spots", "Dimmer", "I0=A3:O2,O0=A4:I1");
    TEST_ASSERT_EQUAL(CreateFilterStatus::NoError, spots.Status);
    const auto channel = OutputPin(spots.Id, 0)->GetConnectedPins().at(0).lock();
    std::static_pointer_cast<DimmerFilter>(RegisteredFilter(spots.Id))->SetState(DimmerControlValue(40, 2));

    // Act
    const auto result = restarted.UpdateFilter(spots.Id, "", "", "I0=A3:O2,I0=A3:O3,O0=A4:I1");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_TRUE(DimmerControlValue(40, 2) == channel->GetStateAs<DimmerControlValue>());
}

void UpdateFilter_MovingShutter_KeepsMovingAndStopsInTime()
{
    // Arrange
    const auto blind = manager->CreateFilter("Blind", "Shutter", "I0=A3:O2,O0=A5:I2,O1=A5:I3", "OpenTime:10,CloseTime:10");
    const auto motor = OutputPin(blind.Id, 0)->GetConnectedPins().at(0).lock();
    std::static_pointer_cast<ShutterFilter>(RegisteredFilter(blind.Id))->Open();

    // Act
    const auto result = manager->UpdateFilter(blind.Id, "", "", "I0=A3:O2,I1=A3:O3,O0=A5:I2,O1=A5:I3");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_TRUE(motor->GetStateAs<DigitalValue>());
    for (auto i = 0; i < 120; i++)
        manager->Every100Ms();
    TEST_ASSERT_FALSE(motor->GetStateAs<DigitalValue>());
}

void UpdateFilter_FailsToStore_KeepsTheFilterAsItWas()
{
    // Arrange
    const auto hall = manager->CreateFilter("Hall", "Light", "I0=A3:O2,O0=A5:I2", "OnDuration:60");
    const auto relay = ControlledPin(hall.Id);
    RegisteredLight(hall.Id)->SetState(DigitalValue(true));
    storage->FailWrites = true;

    // Act
    const auto result = manager->UpdateFilter(hall.Id, "Kitchen", "", "I0=A3:O3,O0=A5:I3", "OnDuration:5");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::FailedToStoreFilter, result.Status);
    TEST_ASSERT_EQUAL_STRING("Hall", RegisteredFilter(hall.Id)->GetName().c_str());
    TEST_ASSERT_EQUAL_STRING("OnDuration:60", RegisteredFilter(hall.Id)->FormatSettings().c_str());
    TEST_ASSERT_TRUE(ControlledPin(hall.Id) == relay);
    TEST_ASSERT_EQUAL(1, OutputPin(hall.Id, 0)->GetConnectedPins().size());
    TEST_ASSERT_EQUAL(1, RegisteredLight(hall.Id)->GetToggleInputPin().lock()->GetConnectedPins().size());
    TEST_ASSERT_TRUE(relay->GetStateAs<DigitalValue>());
}

int main(int argc, char** argv)
{
    UNITY_BEGIN();

    RUN_TEST(UpdateFilter_LightThatIsOn_StaysOn);
    RUN_TEST(UpdateFilter_LightThatIsOn_FeedbackWireRemoved_StaysOn);
    RUN_TEST(UpdateFilter_LightThatIsOn_MovedToAnotherRelay_SwitchesTheOldOneOff);
    RUN_TEST(UpdateFilter_DimmerThatIsOn_KeepsItsLevel);
    RUN_TEST(UpdateFilter_MovingShutter_KeepsMovingAndStopsInTime);
    RUN_TEST(UpdateFilter_FailsToStore_KeepsTheFilterAsItWas);

    RUN_TEST(Start_RestoresTheClimateState);
    RUN_TEST(RunningTimer_SurvivesAnUpdateAndARestart);
    RUN_TEST(Start_ClimateFilterBeforeOthers_RestoresItsState);
    RUN_TEST(UpdateFilter_KeepsTheClimateState);
    RUN_TEST(RemoveFilter_RemovesTheClimateState);
    RUN_TEST(ForgetModule_RemovesTheClimateState);

    RUN_TEST(CreateFilter_WithSettings_StoresThem);
    RUN_TEST(CreateFilter_InvalidSettings_Fails);
    RUN_TEST(UpdateFilter_WithoutSettings_KeepsThem);
    RUN_TEST(UpdateFilter_WithSettings_StartsFromTheDefaults);
    RUN_TEST(UpdateFilter_InvalidSettings_KeepsTheFilterAsItWas);
    RUN_TEST(Start_InvalidSettingsInTheFile_FallsBackToTheDefaults);
    RUN_TEST(SettingThatNoLongerExists_IsDroppedWithTheNextUpdate);

    RUN_TEST(UpdateModule_ShowsInTheDescriptorAndSurvivesARestart);
    RUN_TEST(UpdateModule_ModuleName_ShowsInTheDescriptorAndSurvivesARestart);
    RUN_TEST(UpdateModule_UnknownModule_Fails);

    RUN_TEST(UpdateFilter_SameConnections_TakesOverItsOwnPins);
    RUN_TEST(UpdateFilter_NewConnections_RewritesFileAndFreesOldPins);
    RUN_TEST(UpdateFilter_RegistersTheFilterAgainUnderTheSameId);
    RUN_TEST(UpdateFilter_Rename_KeepsTheId);
    RUN_TEST(UpdateFilter_SameType_Succeeds);
    RUN_TEST(UpdateFilter_OtherType_Fails);
    RUN_TEST(UpdateFilter_InvalidName_Fails);
    RUN_TEST(UpdateFilter_Unknown_ReturnsUnknownFilter);
    RUN_TEST(UpdateFilter_ConnectionFails_KeepsTheExistingFilterConnected);
    RUN_TEST(DescribeModules_WritesTheDescriptorOfEveryModule);
    RUN_TEST(DescribeModules_SendsEachModuleAsItsOwnChunk);
    RUN_TEST(DescribeModules_SendFails_StopsAndReturnsFalse);

    RUN_TEST(Start_LoadsAndRegistersFilters);
    RUN_TEST(Start_LoadsTheNames);
    RUN_TEST(CreateFilter_GeneratesAnId);
    RUN_TEST(CreateFilter_SameNameAsAnother_GetsItsOwnId);
    RUN_TEST(CreateFilter_InvalidName_Fails);
    RUN_TEST(RemoveFilter_RemovesItFromFileAndBridge);
    RUN_TEST(RemoveFilter_DisconnectsItsModulePins);
    RUN_TEST(CreateFilter_SameWireTwice_Fails);
    RUN_TEST(CreateFilter_OnModuleInputInUse_IsOnWhileAnyFilterIsOn);
    RUN_TEST(RemoveFilter_Unknown_ReturnsUnknownFilter);
    RUN_TEST(RemoveFilter_Twice_SecondIsUnknown);
    RUN_TEST(RemoveFilter_Last_RemovesFile);
    RUN_TEST(CreateFilter_SeveralButtonsOnOneInput_EachButtonToggles);
    RUN_TEST(UpdateFilter_SeveralButtons_Fails_KeepsEveryButtonConnected);
    RUN_TEST(UpdateFilter_OneButtonLess_FreesOnlyThatButton);

    return UNITY_END();
}
