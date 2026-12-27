#include <unity.h>
#include <Filters/ClimateFilter.h>
#include <Filters/DimmerFilter.h>
#include <Filters/LightFilter.h>
#include <Filters/ShutterFilter.h>
#include <Filters/SwitchFilter.h>
#include <IPinObserver.h>
#include <Manager.h>
#include <PinFactory.h>

#include "../../Mocks/MockBus.h"
#include "../../Mocks/MockLocalClock.h"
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

    MockBus bus;
    MockLocalClock localClock;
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
    localClock.LocalTime.reset();
    storage = std::make_unique<MockStorage>();
    storage->AddTestFile("Modules.ini", Modules);
    storage->AddTestFile("Filter.ini", Filters);
    bridge = std::make_unique<RecordingBridge>();
    manager = std::make_unique<Manager>(bus, *storage, *bridge, localClock);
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

void UpdateFilter_RegistersTheReplacementUnderTheSameId()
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

// Counts how often an output pin changes, so also when it goes off for just a moment
class ChangeCounter final : private IPinObserver
{
public:
    int Changes = 0;

    explicit ChangeCounter(const std::weak_ptr<Pin>& output)
    {
        Pin::Connect(m_input, output);
        Changes = 0;
    }

private:
    const std::shared_ptr<Pin> m_input = PinFactory::CreateInputPin<DigitalValue>(this);

    void OnPinStateChanged(const Pin&) noexcept override { Changes++; }
};

void UpdateFilter_Rename_KeepsItOnWithoutFeedback()
{
    // Arrange
    constexpr char Connections[] = "I0=A3:O2,O0=A5:I2";
    const auto hall = manager->CreateFilter("Hall", "Light", Connections);
    const auto light = std::static_pointer_cast<LightFilter>(RegisteredFilter(hall.Id));
    light->SetState(DigitalValue(true));
    const ChangeCounter control(light->GetControlOutputPin());

    // Act
    const auto result = manager->UpdateFilter(hall.Id, "Corridor", "", Connections);

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_TRUE(RegisteredFilter(hall.Id) == light);
    TEST_ASSERT_TRUE(ControlledPin(hall.Id)->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(0, control.Changes);
}

void UpdateFilter_SameWires_AreNotMadeAgain()
{
    // Arrange: another light on the same relay
    manager->CreateFilter("Other", "Light", "O0=A5:I1");
    const auto light = std::static_pointer_cast<LightFilter>(RegisteredFilter(LampId));
    const auto relay = ControlledPin(LampId);

    // Act
    manager->UpdateFilter(LampId, "Lamp keuken", "", "I1=A5:O1,O0=A5:I1,I0=A3:O1");

    // Assert: a wire that is made again would be the last one
    TEST_ASSERT_EQUAL(2, relay->GetConnectedPins().size());
    TEST_ASSERT_TRUE(relay->GetConnectedPins()[0].lock() == light->GetControlOutputPin().lock());
}

void UpdateFilter_WhileTheButtonIsPressed_DoesNotToggle()
{
    // Arrange
    const auto light = std::static_pointer_cast<LightFilter>(RegisteredFilter(LampId));
    light->GetToggleInputPin().lock()->GetConnectedPins()[0].lock()->SetState(DigitalValue(true));
    const ChangeCounter control(light->GetControlOutputPin());

    // Act
    manager->UpdateFilter(LampId, "Lamp keuken", "", LampConnections, "OnDuration:60");

    // Assert
    TEST_ASSERT_EQUAL(0, control.Changes);
    TEST_ASSERT_TRUE(ControlledPin(LampId)->GetStateAs<DigitalValue>());
}

void UpdateFilter_FeedbackMovesToAnotherPin_KeepsItOn()
{
    // Arrange: both report that they are on
    const auto light = std::static_pointer_cast<LightFilter>(RegisteredFilter(LampId));
    const auto wouter = std::static_pointer_cast<SwitchFilter>(RegisteredFilter("0000000a"));
    light->GetFeedbackInputPin().lock()->GetConnectedPins()[0].lock()->SetState(DigitalValue(true));
    wouter->GetFeedbackInputPin().lock()->GetConnectedPins()[0].lock()->SetState(DigitalValue(true));
    const ChangeCounter control(light->GetControlOutputPin());

    // Act
    const auto result = manager->UpdateFilter(LampId, "", "", "I0=A3:O1,O0=A5:I1,I1=A5:O0");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_EQUAL(0, control.Changes);
    TEST_ASSERT_EQUAL(1, light->GetFeedbackInputPin().lock()->GetConnectedPins().size());
}

void UpdateFilter_FailsToStore_KeepsTheFilterAsItWas()
{
    // Arrange
    const auto light = std::static_pointer_cast<LightFilter>(RegisteredFilter(LampId));
    const auto relay = ControlledPin(LampId);
    light->SetState(DigitalValue(true));
    storage->FailWrites = true;

    // Act
    const auto result = manager->UpdateFilter(LampId, "Lamp keuken", "", "O0=A5:I2", "OnDuration:60", std::nullopt, "1 06:00 Enabled");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::FailedToStoreFilter, result.Status);
    TEST_ASSERT_TRUE(RegisteredFilter(LampId) == light);
    TEST_ASSERT_EQUAL_STRING("Lamp bureau", light->GetName().c_str());
    TEST_ASSERT_EQUAL_STRING("OnDuration:0", light->FormatSettings().c_str());
    TEST_ASSERT_EQUAL_STRING("", light->GetSchedule().Format().c_str());
    TEST_ASSERT_TRUE(ControlledPin(LampId) == relay);
    TEST_ASSERT_TRUE(relay->GetStateAs<DigitalValue>());
    TEST_ASSERT_TRUE(light->GetToggleInputPin().lock()->IsConnected());
}

void UpdateFilter_SwappedOutputsOfAMovingShutter_StopsIt()
{
    // Arrange
    const auto created = manager->CreateFilter("Shutter", "Shutter", "O0=A5:I4,O1=A5:I5");
    const auto shutter = std::static_pointer_cast<ShutterFilter>(RegisteredFilter(created.Id));
    shutter->Open();
    TEST_ASSERT_TRUE(shutter->GetOpenOutputPin().lock()->GetStateAs<DigitalValue>());

    // Act
    const auto result = manager->UpdateFilter(created.Id, "", "", "O0=A5:I5,O1=A5:I4");

    // Assert: or its motor would reverse without a pause
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_FALSE(shutter->GetOpenOutputPin().lock()->GetConnectedPins()[0].lock()->GetStateAs<DigitalValue>());
    TEST_ASSERT_FALSE(shutter->GetCloseOutputPin().lock()->GetConnectedPins()[0].lock()->GetStateAs<DigitalValue>());
}

void UpdateFilter_RenamedShutter_KeepsMoving()
{
    // Arrange
    constexpr char Connections[] = "O0=A5:I4,O1=A5:I5";
    const auto created = manager->CreateFilter("Shutter", "Shutter", Connections);
    const auto shutter = std::static_pointer_cast<ShutterFilter>(RegisteredFilter(created.Id));
    shutter->Open();

    // Act
    manager->UpdateFilter(created.Id, "Kitchen shutter", "", Connections);

    // Assert
    TEST_ASSERT_TRUE(shutter->GetOpenOutputPin().lock()->GetConnectedPins()[0].lock()->GetStateAs<DigitalValue>());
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

    Manager restarted(bus, *storage, *bridge, localClock);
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

    Manager restarted(bus, *storage, *bridge, localClock);
    restarted.Start();
    TEST_ASSERT_TRUE(Contains(DescribeAllModules(restarted), "Address=5\nName=Fuse box\n"));
}

void UpdateModule_Settings_ShowInTheDescriptorAndSurviveARestart()
{
    // Arrange
    storage->WriteFile("Modules.ini", "[Module]\nType=PushButtonWithTemperature\nAddress=7\nInitialData=0000\n");
    Manager updated(bus, *storage, *bridge, localClock);
    updated.Start();
    TEST_ASSERT_TRUE(Contains(DescribeAllModules(updated), "Setting.TemperatureOffset=Celsius,0,-5,5,0.5\nSettings=TemperatureOffset:0\n"));

    // Act
    const auto status = updated.UpdateModule(7, std::nullopt, {}, "TemperatureOffset:-1.5");

    // Assert
    TEST_ASSERT_EQUAL(UpdateModuleStatus::NoError, status);
    TEST_ASSERT_TRUE(Contains(DescribeAllModules(updated), "Settings=TemperatureOffset:-1.5\n"));

    Manager restarted(bus, *storage, *bridge, localClock);
    restarted.Start();
    TEST_ASSERT_TRUE(Contains(DescribeAllModules(restarted), "Settings=TemperatureOffset:-1.5\n"));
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
    TEST_ASSERT_EQUAL_STRING("StartDelay:120,PumpOverrun:30", RegisteredFilter(heating.Id)->FormatSettings().c_str());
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
    Manager restarted(bus, *storage, *bridge, localClock);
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
    Manager restarted(bus, *storage, *bridge, localClock);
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
    Manager restarted(bus, *storage, *bridge, localClock);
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

    // Act & Assert: the replacement continues
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, manager->UpdateFilter(hall.Id, "Corridor", "", Connections).Status);
    manager->Every100Ms();
    TEST_ASSERT_TRUE(isOn(hall.Id));

    // Act & Assert: so does the filter after a restart, until the time is over
    manager.reset();
    Manager restarted(bus, *storage, *bridge, localClock);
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
    Manager restarted(bus, *storage, *bridge, localClock);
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
    RegisteredClimate(room.Id)->SetTargetTemperature(19.0f);

    // Act
    const auto result = manager->UpdateFilter(room.Id, "Bedroom", "", RoomConnections, "NightTemperature:16");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_EQUAL(ClimatePreset::Night, RegisteredClimate(room.Id)->GetPreset());
    TEST_ASSERT_EQUAL_FLOAT(19.0f, RegisteredClimate(room.Id)->GetTargetTemperature());
}

constexpr char RoomSchedule[] = "12345 05:45 Day,12345 08:00 Night";

void CreateFilter_ClimateWithSchedule_FollowsItAfterARestart()
{
    // Arrange
    const auto room = manager->CreateFilter("Room", "Climate", RoomConnections, {}, {}, RoomSchedule);
    TEST_ASSERT_EQUAL(CreateFilterStatus::NoError, room.Status);
    TEST_ASSERT_TRUE(Contains(ReadFile("Filter.ini"), std::string("Schedule=") + RoomSchedule + "\n"));
    RegisteredClimate(room.Id)->SetMode(ClimateMode::Auto);
    manager.reset();

    // Act
    Manager restarted(bus, *storage, *bridge, localClock);
    restarted.Start();
    localClock.Set(0, 12, 0);
    restarted.Every100Ms();

    // Assert
    TEST_ASSERT_EQUAL(ClimateMode::Auto, RegisteredClimate(room.Id)->GetMode());
    TEST_ASSERT_EQUAL(ClimatePreset::Night, RegisteredClimate(room.Id)->GetPreset());
}

void CreateFilter_InvalidSchedule_Fails()
{
    TEST_ASSERT_EQUAL(CreateFilterStatus::InvalidSchedule, manager->CreateFilter("Room", "Climate", RoomConnections, {}, {}, "1 25:00 Day").Status);
    TEST_ASSERT_EQUAL(CreateFilterStatus::InvalidSchedule, manager->CreateFilter("Hall", "Light", "O0=A5:I2", {}, {}, RoomSchedule).Status);
    TEST_ASSERT_EQUAL(CreateFilterStatus::ScheduleNotSupported, manager->CreateFilter("Hall", "Switch", "O0=A5:I2", {}, {}, RoomSchedule).Status);
    TEST_ASSERT_EQUAL_STRING(Filters, ReadFile("Filter.ini").c_str());
}

void UpdateFilter_Schedule_IsKeptReplacedOrCleared()
{
    // Arrange
    const auto room = manager->CreateFilter("Room", "Climate", RoomConnections, {}, {}, RoomSchedule);
    const auto update = [&](std::optional<std::string_view> schedule)
    {
        return manager->UpdateFilter(room.Id, "", "", RoomConnections, std::nullopt, std::nullopt, schedule).Status;
    };

    // Act & Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, update(std::nullopt));
    TEST_ASSERT_EQUAL_STRING(RoomSchedule, RegisteredClimate(room.Id)->GetSchedule().Format().c_str());
    TEST_ASSERT_TRUE(Contains(ReadFile("Filter.ini"), std::string("Schedule=") + RoomSchedule + "\n"));

    TEST_ASSERT_EQUAL(UpdateFilterStatus::InvalidReplacement, update("1 25:00 Day"));
    TEST_ASSERT_EQUAL_STRING(RoomSchedule, RegisteredClimate(room.Id)->GetSchedule().Format().c_str());

    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, update("67 08:00 Day"));
    TEST_ASSERT_TRUE(Contains(ReadFile("Filter.ini"), "Schedule=67 08:00 Day\n"));

    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, update(""));
    TEST_ASSERT_FALSE(Contains(ReadFile("Filter.ini"), "Schedule="));
}

void OnInputSchedule_AlreadyCountsWhileConnecting()
{
    // Arrange: a sensor that sees motion while the on input is disabled
    constexpr char Connections[] = "I2=A3:O1,O0=A5:I2";
    constexpr char Schedule[] = "1234567 22:00 Enabled,1234567 06:30 Disabled";
    localClock.Set(0, 12, 0);
    const auto sensor = RegisteredLight(LampId)->GetToggleInputPin().lock()->GetConnectedPins().at(0).lock();
    sensor->SetState(DigitalValue(true));
    const auto isOn = [](std::string_view id) -> bool
    {
        return RegisteredLight(id)->GetControlOutputPin().lock()->GetStateAs<DigitalValue>();
    };

    // Act & Assert
    const auto hall = manager->CreateFilter("Hall", "Light", Connections, {}, {}, Schedule);
    TEST_ASSERT_EQUAL(CreateFilterStatus::NoError, hall.Status);
    TEST_ASSERT_FALSE(isOn(hall.Id));

    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, manager->UpdateFilter(hall.Id, "Corridor", "", Connections).Status);
    TEST_ASSERT_FALSE(isOn(hall.Id));
}

void RemoveFilter_AnotherFilter_KeepsTheScheduleInTheFile()
{
    // Arrange
    manager->CreateFilter("Room", "Climate", RoomConnections, {}, {}, RoomSchedule);

    // Act
    manager->RemoveFilter(LampId);

    // Assert
    TEST_ASSERT_TRUE(Contains(ReadFile("Filter.ini"), std::string("Schedule=") + RoomSchedule + "\n"));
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
    Manager restarted(bus, *storage, otherBridge, localClock);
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

void Start_DimmerThatWasOn_IsOnAgain()
{
    // Arrange
    manager.reset();
    storage->WriteFile("Modules.ini", "[Module]\nType=Dimmer\nAddress=4\nInitialData=0000\n");
    storage->WriteFile("Filter.ini", "[Filter]\nId=0000000d\nName=Living\nType=Dimmer\nConnections=O0=A4:I0\n");
    storage->WriteFile("State_0000000d.ini", "[State]\nLevel=60\nOnTimer=Stopped\nCurrent=60\n");

    // Act
    Manager restarted(bus, *storage, *bridge, localClock);
    restarted.Start();

    // Assert
    const auto dimmer = std::static_pointer_cast<DimmerFilter>(RegisteredFilter("0000000d"));
    TEST_ASSERT_EQUAL(60, dimmer->GetControlOutputPin().lock()->GetStateAs<DimmerControlValue>().GetPercentage());
}

namespace
{
    // Pressed by button 8 of the push buttons, with output 8 of the teleruptors as its LED
    constexpr char GroupConnections[] = "I0=A3:O7,O0=A5:I7";

    std::shared_ptr<LightFilter> LightById(std::string_view id)
    {
        return std::static_pointer_cast<LightFilter>(RegisteredFilter(id));
    }

    // Without feedback from the module, so the tests can switch it on themselves
    std::string CreateLight(std::string_view name, std::string_view connections = "O0=A5:I2")
    {
        const auto result = manager->CreateFilter(name, "Light", connections);
        TEST_ASSERT_EQUAL(CreateFilterStatus::NoError, result.Status);
        return result.Id;
    }

    std::string CreateGroup(std::string_view name, std::string_view members)
    {
        const auto result = manager->CreateFilter(name, "Group", GroupConnections, {}, members);
        TEST_ASSERT_EQUAL(CreateFilterStatus::NoError, result.Status);
        return result.Id;
    }

    std::shared_ptr<Pin> ConnectedPin(const std::string& id, PinDirection direction)
    {
        return RegisteredFilter(id)->GetPin(direction, 0).lock()->GetConnectedPins()[0].lock();
    }

    void PressGroupButton(const std::string& groupId)
    {
        const auto button = ConnectedPin(groupId, PinDirection::Input);
        button->SetState(DigitalValue(true));
        button->SetState(DigitalValue(false));
    }

    bool IsGroupLedOn(const std::string& groupId)
    {
        return ConnectedPin(groupId, PinDirection::Output)->GetStateAs<DigitalValue>();
    }

    bool IsLightOn(std::string_view id)
    {
        return LightById(id)->GetControlOutputPin().lock()->GetStateAs<DigitalValue>();
    }

    void AssertGroupWorks(const std::string& groupId, std::string_view lightId)
    {
        TEST_ASSERT_FALSE(IsGroupLedOn(groupId));
        LightById(lightId)->SetState(DigitalValue(true));
        TEST_ASSERT_TRUE(IsGroupLedOn(groupId));
        PressGroupButton(groupId);
        TEST_ASSERT_FALSE(IsLightOn(lightId));
        TEST_ASSERT_FALSE(IsGroupLedOn(groupId));
    }
}

void CreateFilter_Group_StoresAndLinksItsMembers()
{
    // Arrange
    const auto hall = CreateLight("Hall", "O0=A5:I2");
    const auto stairs = CreateLight("Stairs", "O0=A5:I3");

    // Act
    const auto group = CreateGroup("Downstairs", hall + "," + stairs);

    // Assert
    TEST_ASSERT_TRUE(Contains(ReadFile("Filter.ini"), "Members=" + hall + "," + stairs + "\n"));
    AssertGroupWorks(group, hall);
    AssertGroupWorks(group, stairs);
}

void CreateFilter_GroupWithInvalidMember_Fails()
{
    // Arrange
    const auto hall = CreateLight("Hall");
    const auto group = CreateGroup("Downstairs", hall);
    const auto passthrough = manager->CreateFilter("Sensor", "DigitalPassthrough", "I0=A3:O6");
    const std::string before = ReadFile("Filter.ini");

    // Act & Assert
    for (const std::string& member : { std::string("ffffffff"), group, passthrough.Id })
    {
        const auto result = manager->CreateFilter("House", "Group", GroupConnections, {}, hall + "," + member);
        TEST_ASSERT_EQUAL(CreateFilterStatus::InvalidMember, result.Status);
    }
    TEST_ASSERT_EQUAL_STRING(before.c_str(), ReadFile("Filter.ini").c_str());
}

void CreateFilter_LightWithMembers_Fails()
{
    TEST_ASSERT_EQUAL(CreateFilterStatus::MembersNotSupported, manager->CreateFilter("Hall", "Light", "O0=A5:I2", {}, LampId).Status);
    TEST_ASSERT_EQUAL_STRING(Filters, ReadFile("Filter.ini").c_str());
}

void Start_GroupBeforeItsMembers_LinksThem()
{
    // Arrange
    manager.reset();
    storage->WriteFile("Filter.ini",
        "[Filter]\nId=0000000e\nName=Downstairs\nType=Group\nConnections=I0=A3:O7,O0=A5:I7\nMembers=0000000c\n\n"
        "[Filter]\nId=0000000c\nName=Hall\nType=Light\nConnections=O0=A5:I2\n");

    // Act
    manager = std::make_unique<Manager>(bus, *storage, *bridge, localClock);
    manager->Start();

    // Assert
    AssertGroupWorks("0000000e", "0000000c");
}

void Start_GroupWithUnknownMember_LinksTheOthers()
{
    // Arrange
    manager.reset();
    storage->WriteFile("Filter.ini",
        "[Filter]\nId=0000000c\nName=Hall\nType=Light\nConnections=O0=A5:I2\n\n"
        "[Filter]\nId=0000000e\nName=Downstairs\nType=Group\nConnections=I0=A3:O7,O0=A5:I7\nMembers=ffffffff,0000000c\n");

    // Act
    manager = std::make_unique<Manager>(bus, *storage, *bridge, localClock);
    manager->Start();

    // Assert
    AssertGroupWorks("0000000e", "0000000c");
}

void UpdateFilter_MemberOfAGroup_StaysInTheGroup()
{
    // Arrange
    const auto hall = CreateLight("Hall");
    const auto group = CreateGroup("Downstairs", hall);

    // Act
    const auto result = manager->UpdateFilter(hall, "Hallway", "", "O0=A5:I4");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    AssertGroupWorks(group, hall);
}

void UpdateFilter_MemberOfAGroup_Fails_StaysInTheGroup()
{
    // Arrange
    const auto hall = CreateLight("Hall");
    const auto group = CreateGroup("Downstairs", hall);

    // Act: the same wire twice
    const auto result = manager->UpdateFilter(hall, "", "", "O0=A5:I4,O0=A5:I4");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::InvalidReplacement, result.Status);
    AssertGroupWorks(group, hall);
}

void UpdateFilter_GroupWithoutMembers_KeepsThem()
{
    // Arrange
    const auto hall = CreateLight("Hall");
    const auto group = CreateGroup("Downstairs", hall);

    // Act
    const auto result = manager->UpdateFilter(group, "Ground floor", "", GroupConnections);

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_TRUE(Contains(ReadFile("Filter.ini"), "Members=" + hall + "\n"));
    AssertGroupWorks(group, hall);
}

void UpdateFilter_GroupWithOtherMembers_ReplacesThem()
{
    // Arrange
    const auto hall = CreateLight("Hall", "O0=A5:I2");
    const auto stairs = CreateLight("Stairs", "O0=A5:I3");
    const auto group = CreateGroup("Downstairs", hall);

    // Act
    const auto result = manager->UpdateFilter(group, "", "", GroupConnections, std::nullopt, stairs);

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    AssertGroupWorks(group, stairs);
    LightById(hall)->SetState(DigitalValue(true));
    TEST_ASSERT_FALSE(IsGroupLedOn(group));
    PressGroupButton(group);
    TEST_ASSERT_TRUE(IsLightOn(hall));
}

void UpdateFilter_GroupWithOtherMembersThatAreOn_StaysOn()
{
    // Arrange
    const auto hall = CreateLight("Hall", "O0=A5:I2");
    const auto stairs = CreateLight("Stairs", "O0=A5:I3");
    const auto group = CreateGroup("Downstairs", hall);
    LightById(hall)->SetState(DigitalValue(true));
    LightById(stairs)->SetState(DigitalValue(true));
    const ChangeCounter anyOn(RegisteredFilter(group)->GetPin(PinDirection::Output, 0));

    // Act
    manager->UpdateFilter(group, "", "", GroupConnections, std::nullopt, stairs);

    // Assert
    TEST_ASSERT_TRUE(IsGroupLedOn(group));
    TEST_ASSERT_EQUAL(0, anyOn.Changes);
}

void UpdateFilter_MemberThatIsOn_KeepsTheGroupOn()
{
    // Arrange
    const auto hall = CreateLight("Hall");
    const auto group = CreateGroup("Downstairs", hall);
    LightById(hall)->SetState(DigitalValue(true));
    const ChangeCounter anyOn(RegisteredFilter(group)->GetPin(PinDirection::Output, 0));

    // Act
    manager->UpdateFilter(hall, "Hallway", "", "O0=A5:I2");

    // Assert
    TEST_ASSERT_TRUE(IsGroupLedOn(group));
    TEST_ASSERT_EQUAL(0, anyOn.Changes);
}

void UpdateFilter_GroupWithEmptyMembers_ClearsThem()
{
    // Arrange
    const auto hall = CreateLight("Hall");
    const auto group = CreateGroup("Downstairs", hall);

    // Act
    const auto result = manager->UpdateFilter(group, "", "", GroupConnections, std::nullopt, "");

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::NoError, result.Status);
    TEST_ASSERT_FALSE(Contains(ReadFile("Filter.ini"), "Members="));
    TEST_ASSERT_FALSE(LightById(hall)->GetOffInputPin().lock()->IsConnected());
}

void UpdateFilter_GroupWithInvalidMember_KeepsTheGroupAsItWas()
{
    // Arrange
    const auto hall = CreateLight("Hall");
    const auto group = CreateGroup("Downstairs", hall);
    const std::string before = ReadFile("Filter.ini");

    // Act
    const auto result = manager->UpdateFilter(group, "", "", GroupConnections, std::nullopt, group);

    // Assert
    TEST_ASSERT_EQUAL(UpdateFilterStatus::InvalidReplacement, result.Status);
    TEST_ASSERT_EQUAL(CreateFilterStatus::InvalidMember, result.Replacement.Status);
    TEST_ASSERT_EQUAL_STRING(before.c_str(), ReadFile("Filter.ini").c_str());
    AssertGroupWorks(group, hall);
}

void RemoveFilter_MemberOfGroups_LeavesEveryGroup()
{
    // Arrange
    const auto hall = CreateLight("Hall", "O0=A5:I2");
    const auto stairs = CreateLight("Stairs", "O0=A5:I3");
    const auto downstairs = CreateGroup("Downstairs", hall + "," + stairs);
    CreateGroup("House", hall);

    // Act
    TEST_ASSERT_EQUAL(RemoveFilterStatus::NoError, manager->RemoveFilter(hall));

    // Assert
    const std::string file = ReadFile("Filter.ini");
    TEST_ASSERT_FALSE(Contains(file, hall));
    TEST_ASSERT_TRUE(Contains(file, "Members=" + stairs + "\n"));
    TEST_ASSERT_TRUE(Contains(file, "Name=House"));
    AssertGroupWorks(downstairs, stairs);
}

void RemoveFilter_NotInAGroup_KeepsTheMembersInTheFile()
{
    // Arrange
    const auto hall = CreateLight("Hall");
    CreateGroup("Downstairs", hall);

    // Act
    TEST_ASSERT_EQUAL(RemoveFilterStatus::NoError, manager->RemoveFilter(LampId));

    // Assert
    TEST_ASSERT_TRUE(Contains(ReadFile("Filter.ini"), "Members=" + hall + "\n"));
}

void ForgetModule_RemovesItsFiltersFromTheGroups()
{
    // Arrange
    manager.reset();
    storage->WriteFile("Modules.ini", std::string(Modules) + "\n[Module]\nType=Teleruptor\nAddress=6\nInitialData=0008\n");
    manager = std::make_unique<Manager>(bus, *storage, *bridge, localClock);
    manager->Start();
    const auto hall = CreateLight("Hall", "O0=A6:I0");
    const auto stairs = CreateLight("Stairs", "O0=A5:I3");
    const auto group = CreateGroup("Downstairs", hall + "," + stairs);

    // Act
    TEST_ASSERT_TRUE(manager->ForgetModule(6));

    // Assert
    const std::string file = ReadFile("Filter.ini");
    TEST_ASSERT_FALSE(Contains(file, hall));
    TEST_ASSERT_TRUE(Contains(file, "Members=" + stairs + "\n"));
    AssertGroupWorks(group, stairs);
}

namespace
{
    // Output 7 of the module with an IR receiver switches a lamp
    void StartWithIrCodes(std::string_view irCodes)
    {
        manager.reset();
        storage->WriteFile("Modules.ini", std::string(Modules) + "\n[Module]\nType=PushButtonWithIr\nAddress=9\nInitialData=0000\n" + std::string(irCodes));
        storage->WriteFile("Filter.ini", "[Filter]\nId=0000000a\nName=Lamp\nType=Switch\nConnections=I0=A9:O7,O0=A5:I0\n");
        manager = std::make_unique<Manager>(bus, *storage, *bridge, localClock);
        manager->Start();
    }
}

void ForgetIrCode_OnlyWhenNotConnected()
{
    StartWithIrCodes("IrCode.6=F8111\nIrCode.7=F8333\nOutput.7=Mute\n");

    TEST_ASSERT_EQUAL(IrCodeStatus::StillConnected, manager->ForgetIrCode(9, 7));
    TEST_ASSERT_TRUE(manager->RemoveFilter("0000000a") == RemoveFilterStatus::NoError);
    TEST_ASSERT_EQUAL(IrCodeStatus::NoError, manager->ForgetIrCode(9, 7));

    const auto modules = ReadFile("Modules.ini");
    TEST_ASSERT_TRUE(Contains(modules, "IrCode.6=F8111\n"));
    TEST_ASSERT_FALSE(Contains(modules, "IrCode.7"));
    TEST_ASSERT_FALSE(Contains(modules, "Mute"));

    storage->FailWrites = true;
    TEST_ASSERT_EQUAL(IrCodeStatus::FailedToStoreModules, manager->ForgetIrCode(9, 6));
}

void ForgetIrCode_Impossible_Fails()
{
    StartWithIrCodes("");

    TEST_ASSERT_EQUAL(IrCodeStatus::UnknownModule, manager->ForgetIrCode(99, 6));
    TEST_ASSERT_EQUAL(IrCodeStatus::NoIrReceiver, manager->ForgetIrCode(5, 6));
    TEST_ASSERT_EQUAL(IrCodeStatus::UnknownCode, manager->ForgetIrCode(9, 0));
    TEST_ASSERT_EQUAL(IrCodeStatus::UnknownCode, manager->ForgetIrCode(9, 6));
}

void Start_IrCodeIsLost_KeepsTheFilter()
{
    StartWithIrCodes("");

    TEST_ASSERT_EQUAL_STRING("0000000a", bridge->Registered.back().c_str());
}

void DescribeModules_ContainsTheIrCodes()
{
    StartWithIrCodes("IrCode.7=F8333\n");

    std::string descriptors;
    manager->DescribeModules([&](std::string_view chunk) { descriptors.append(chunk); return true; });

    TEST_ASSERT_TRUE(Contains(descriptors, "Output.25=,DigitalValue\nIrCode.7=F8333\n"));
}

void UpdateModule_IrCodes_AreStoredWithTheNames()
{
    StartWithIrCodes("IrCode.6=F8111\nIrCode.8=F8555\n");

    TEST_ASSERT_TRUE(manager->UpdateModule(9, "Sofa", { { PinDirection::Output, 7, "Mute" } }, {}, { { 6, "F8999" }, { 7, "F8333" } }) == UpdateModuleStatus::NoError);

    const auto modules = ReadFile("Modules.ini");
    TEST_ASSERT_TRUE(Contains(modules, "Name=Sofa\nIrCode.6=F8999\nIrCode.7=F8333\nIrCode.8=F8555\nOutput.7=Mute\n"));
}

void UpdateModule_IrCodes_CanTradePlaces()
{
    StartWithIrCodes("IrCode.6=F8111\nIrCode.7=F8333\n");

    TEST_ASSERT_TRUE(manager->UpdateModule(9, std::nullopt, {}, {}, { { 6, "F8333" }, { 7, "F8111" } }) == UpdateModuleStatus::NoError);

    TEST_ASSERT_TRUE(Contains(ReadFile("Modules.ini"), "IrCode.6=F8333\nIrCode.7=F8111\n"));
}

void UpdateModule_InvalidIrCodes_ChangesNothing()
{
    StartWithIrCodes("IrCode.6=F8111\nIrCode.8=F8555\n");

    const auto update = [](uint8_t address, const std::vector<IrCodeUpdate>& irCodes, std::string_view name = "Sofa")
    {
        return manager->UpdateModule(address, name, {}, {}, irCodes);
    };

    TEST_ASSERT_TRUE(update(99, { { 6, "F8333" } }) == UpdateModuleStatus::UnknownModule);
    TEST_ASSERT_TRUE(update(5, { { 6, "F8333" } }) == UpdateModuleStatus::NoIrReceiver);
    TEST_ASSERT_TRUE(update(9, { { 6, "F8333" }, { 5, "F8999" } }) == UpdateModuleStatus::InvalidIrCode);
    TEST_ASSERT_TRUE(update(9, { { 6, "F8333" }, { 26, "F8999" } }) == UpdateModuleStatus::InvalidIrCode);
    TEST_ASSERT_TRUE(update(9, { { 6, "F8333" }, { 7, "" } }) == UpdateModuleStatus::InvalidIrCode);
    TEST_ASSERT_TRUE(update(9, { { 6, "F8333" }, { 7, "F80" } }) == UpdateModuleStatus::InvalidIrCode);
    TEST_ASSERT_TRUE(update(9, { { 6, "F8333" }, { 7, "F8333" } }) == UpdateModuleStatus::DuplicateIrCode);
    TEST_ASSERT_TRUE(update(9, { { 7, "E8555" } }) == UpdateModuleStatus::DuplicateIrCode); // Almost the one of output 8
    TEST_ASSERT_TRUE(update(9, { { 6, "F8333" } }, "a,b") == UpdateModuleStatus::InvalidModuleName);

    storage->FailWrites = true;
    TEST_ASSERT_TRUE(update(9, { { 6, "F8333" } }) == UpdateModuleStatus::FailedToStoreModules);

    std::string descriptors;
    manager->DescribeModules([&](std::string_view chunk) { descriptors.append(chunk); return true; });
    TEST_ASSERT_TRUE(Contains(descriptors, "Output.25=,DigitalValue\nIrCode.6=F8111\nIrCode.8=F8555\n"));
    TEST_ASSERT_FALSE(Contains(descriptors, "Sofa"));
}

void TryParseIrCodeKey_OnlyAcceptsAnOutput()
{
    TEST_ASSERT_EQUAL(6, TryParseIrCodeKey("IrCode.6").value());
    TEST_ASSERT_EQUAL(25, TryParseIrCodeKey("IrCode.25").value());
    for (const auto key : { "IrCode.", "IrCode.x", "IrCode.-1", "IrCode.256", "Output.6", "IrCode" })
        TEST_ASSERT_FALSE(TryParseIrCodeKey(key).has_value());
}

void LearnIrCode_WaitsForACode()
{
    StartWithIrCodes("");

    TEST_ASSERT_EQUAL(IrCodeStatus::WaitingForCode, manager->LearnIrCode(9).Status);
    TEST_ASSERT_EQUAL(IrCodeStatus::NoIrReceiver, manager->LearnIrCode(5).Status);
    TEST_ASSERT_EQUAL(IrCodeStatus::UnknownModule, manager->LearnIrCode(99).Status);
}

int main(int argc, char** argv)
{
    UNITY_BEGIN();

    RUN_TEST(Start_RestoresTheClimateState);
    RUN_TEST(Start_DimmerThatWasOn_IsOnAgain);

    RUN_TEST(CreateFilter_Group_StoresAndLinksItsMembers);
    RUN_TEST(CreateFilter_GroupWithInvalidMember_Fails);
    RUN_TEST(CreateFilter_LightWithMembers_Fails);
    RUN_TEST(Start_GroupBeforeItsMembers_LinksThem);
    RUN_TEST(Start_GroupWithUnknownMember_LinksTheOthers);
    RUN_TEST(UpdateFilter_MemberOfAGroup_StaysInTheGroup);
    RUN_TEST(UpdateFilter_MemberOfAGroup_Fails_StaysInTheGroup);
    RUN_TEST(UpdateFilter_GroupWithoutMembers_KeepsThem);
    RUN_TEST(UpdateFilter_GroupWithOtherMembers_ReplacesThem);
    RUN_TEST(UpdateFilter_GroupWithOtherMembersThatAreOn_StaysOn);
    RUN_TEST(UpdateFilter_MemberThatIsOn_KeepsTheGroupOn);
    RUN_TEST(UpdateFilter_GroupWithEmptyMembers_ClearsThem);
    RUN_TEST(UpdateFilter_GroupWithInvalidMember_KeepsTheGroupAsItWas);
    RUN_TEST(RemoveFilter_MemberOfGroups_LeavesEveryGroup);
    RUN_TEST(RemoveFilter_NotInAGroup_KeepsTheMembersInTheFile);
    RUN_TEST(ForgetModule_RemovesItsFiltersFromTheGroups);

    RUN_TEST(RunningTimer_SurvivesAnUpdateAndARestart);
    RUN_TEST(Start_ClimateFilterBeforeOthers_RestoresItsState);
    RUN_TEST(UpdateFilter_KeepsTheClimateState);
    RUN_TEST(CreateFilter_ClimateWithSchedule_FollowsItAfterARestart);
    RUN_TEST(CreateFilter_InvalidSchedule_Fails);
    RUN_TEST(UpdateFilter_Schedule_IsKeptReplacedOrCleared);
    RUN_TEST(OnInputSchedule_AlreadyCountsWhileConnecting);
    RUN_TEST(RemoveFilter_AnotherFilter_KeepsTheScheduleInTheFile);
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
    RUN_TEST(UpdateModule_Settings_ShowInTheDescriptorAndSurviveARestart);
    RUN_TEST(UpdateModule_UnknownModule_Fails);

    RUN_TEST(UpdateFilter_SameConnections_TakesOverItsOwnPins);
    RUN_TEST(UpdateFilter_NewConnections_RewritesFileAndFreesOldPins);
    RUN_TEST(UpdateFilter_RegistersTheReplacementUnderTheSameId);
    RUN_TEST(UpdateFilter_Rename_KeepsTheId);
    RUN_TEST(UpdateFilter_Rename_KeepsItOnWithoutFeedback);
    RUN_TEST(UpdateFilter_SameWires_AreNotMadeAgain);
    RUN_TEST(UpdateFilter_WhileTheButtonIsPressed_DoesNotToggle);
    RUN_TEST(UpdateFilter_FeedbackMovesToAnotherPin_KeepsItOn);
    RUN_TEST(UpdateFilter_FailsToStore_KeepsTheFilterAsItWas);
    RUN_TEST(UpdateFilter_SwappedOutputsOfAMovingShutter_StopsIt);
    RUN_TEST(UpdateFilter_RenamedShutter_KeepsMoving);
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

    RUN_TEST(ForgetIrCode_OnlyWhenNotConnected);
    RUN_TEST(ForgetIrCode_Impossible_Fails);
    RUN_TEST(Start_IrCodeIsLost_KeepsTheFilter);
    RUN_TEST(DescribeModules_ContainsTheIrCodes);
    RUN_TEST(LearnIrCode_WaitsForACode);
    RUN_TEST(UpdateModule_IrCodes_AreStoredWithTheNames);
    RUN_TEST(UpdateModule_IrCodes_CanTradePlaces);
    RUN_TEST(UpdateModule_InvalidIrCodes_ChangesNothing);
    RUN_TEST(TryParseIrCodeKey_OnlyAcceptsAnOutput);

    return UNITY_END();
}
