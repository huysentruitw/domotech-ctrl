#include <unity.h>
#include <memory>
#include <vector>

#include <ModuleCollection.h>
#include <ModuleFactory.h>
#include <Module.h>
#include <Modules/PushButtonIrModule.h>
#include <PinFactory.h>

#include <string>
#include "../../Mocks/MockBus.h"
#include "../../Mocks/MockModule.h"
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

void ModuleCollection_Constructor_FileMissing_InitializesEmpty()
{
    // Arrange & Act
    ModuleCollection collection(mockStorage, "test.ini");

    // Assert
    TEST_ASSERT_EQUAL(0, collection.Count());
}

void ModuleCollection_Constructor_FileWithContent_LoadsModules()
{
    // Arrange
    mockStorage.Format();
    mockStorage.AddTestFile("modules.ini", "[Module]\nType=PushButton\nAddress=42\nInitialData=0000\n");
    ModuleCollection collection(mockStorage, "modules.ini");
    
    // Create a simple factory
    auto factory = [](ModuleType type, uint8_t address, uint16_t initialData)
    {
        return std::make_unique<MockModule>(MockBus(), type, address, initialData);
    };

    // Act
    bool result = collection.LoadFromFile(factory);

    // Assert
    TEST_ASSERT_TRUE(result);
    TEST_ASSERT_GREATER_THAN(0, collection.Count());
}

void ModuleCollection_Add_AddsSingleModule()
{
    // Arrange
    MockBus bus;
    ModuleCollection collection(mockStorage, "test.ini");
    std::vector<std::unique_ptr<Module>> modules;
    modules.push_back(std::make_unique<MockModule>(bus, ModuleType::PushButton, 1, 0x0000));

    // Act
    bool result = collection.Add(std::move(modules));

    // Assert
    TEST_ASSERT_TRUE(result);
    TEST_ASSERT_EQUAL(1, collection.Count());
}

void ModuleCollection_Add_AddsMultipleModules()
{
    // Arrange
    MockBus bus;
    ModuleCollection collection(mockStorage, "test.ini");
    std::vector<std::unique_ptr<Module>> modules;
    modules.push_back(std::make_unique<MockModule>(bus, ModuleType::PushButton, 1, 0x0000));
    modules.push_back(std::make_unique<MockModule>(bus, ModuleType::Input, 2, 0x0000));
    modules.push_back(std::make_unique<MockModule>(bus, ModuleType::Dimmer, 3, 0x0000));

    // Act
    bool result = collection.Add(std::move(modules));

    // Assert
    TEST_ASSERT_TRUE(result);
    TEST_ASSERT_EQUAL(3, collection.Count());
}

void ModuleCollection_TryGetModuleByAddress_ReturnsModuleIfExists()
{
    // Arrange
    MockBus bus;
    ModuleCollection collection(mockStorage, "test.ini");
    std::vector<std::unique_ptr<Module>> modules;
    modules.push_back(std::make_unique<MockModule>(bus, ModuleType::PushButton, 42, 0x0000));
    collection.Add(std::move(modules));

    // Act
    auto module = collection.TryGetModuleByAddress(42);

    // Assert
    TEST_ASSERT_NOT_NULL(module.get());
    TEST_ASSERT_EQUAL(42, module->GetAddress());
    TEST_ASSERT_EQUAL(ModuleType::PushButton, module->GetType());
}

void ModuleCollection_TryGetModuleByAddress_ReturnsNullIfNotExists()
{
    // Arrange
    MockBus bus;
    ModuleCollection collection(mockStorage, "test.ini");
    std::vector<std::unique_ptr<Module>> modules;
    modules.push_back(std::make_unique<MockModule>(bus, ModuleType::PushButton, 42, 0x0000));
    collection.Add(std::move(modules));

    // Act
    auto module = collection.TryGetModuleByAddress(99);

    // Assert
    TEST_ASSERT_NULL(module.get());
}

void ModuleCollection_Iterator_IteratesAllModules()
{
    // Arrange
    MockBus bus;
    ModuleCollection collection(mockStorage, "test.ini");
    std::vector<std::unique_ptr<Module>> modules;
    modules.push_back(std::make_unique<MockModule>(bus, ModuleType::PushButton, 1, 0x0000));
    modules.push_back(std::make_unique<MockModule>(bus, ModuleType::Input, 2, 0x0000));
    modules.push_back(std::make_unique<MockModule>(bus, ModuleType::Dimmer, 3, 0x0000));
    collection.Add(std::move(modules));

    // Act & Assert
    int count = 0;
    for (const auto& module : collection)
    {
        count++;
        TEST_ASSERT_NOT_NULL(module.get());
    }
    
    TEST_ASSERT_EQUAL(3, count);
}

void ModuleCollection_Add_AppendsToExistingModules()
{
    // Arrange
    MockBus bus;
    ModuleCollection collection(mockStorage, "test.ini");
    
    // Add first set of modules
    std::vector<std::unique_ptr<Module>> modules1;
    modules1.push_back(std::make_unique<MockModule>(bus, ModuleType::PushButton, 1, 0x0000));
    collection.Add(std::move(modules1));
    TEST_ASSERT_EQUAL(1, collection.Count());

    // Add second set of modules
    std::vector<std::unique_ptr<Module>> modules2;
    modules2.push_back(std::make_unique<MockModule>(bus, ModuleType::Input, 2, 0x0000));
    modules2.push_back(std::make_unique<MockModule>(bus, ModuleType::Dimmer, 3, 0x0000));
    
    // Act
    collection.Add(std::move(modules2));

    // Assert
    TEST_ASSERT_EQUAL(3, collection.Count());
    TEST_ASSERT_NOT_NULL(collection.TryGetModuleByAddress(1).get());
    TEST_ASSERT_NOT_NULL(collection.TryGetModuleByAddress(2).get());
    TEST_ASSERT_NOT_NULL(collection.TryGetModuleByAddress(3).get());
}

void ModuleCollection_Remove_RemovesModuleAndSaves()
{
    // Arrange
    MockBus bus;
    MockStorage storage;
    ModuleCollection collection(storage, "test.ini");
    std::vector<std::unique_ptr<Module>> modules;
    modules.push_back(std::make_unique<MockModule>(bus, ModuleType::PushButton, 1, 0x0000));
    modules.push_back(std::make_unique<MockModule>(bus, ModuleType::Input, 2, 0x0000));
    collection.Add(std::move(modules));

    // Act
    const bool result = collection.Remove(1);

    // Assert
    TEST_ASSERT_TRUE(result);
    TEST_ASSERT_EQUAL(1, collection.Count());
    TEST_ASSERT_NULL(collection.TryGetModuleByAddress(1).get());

    ModuleCollection reloaded(storage, "test.ini");
    reloaded.LoadFromFile([&](ModuleType type, uint8_t address, uint16_t initialData) -> std::unique_ptr<Module>
    {
        return std::make_unique<MockModule>(bus, type, address, initialData);
    });
    TEST_ASSERT_EQUAL(1, reloaded.Count());
    TEST_ASSERT_NOT_NULL(reloaded.TryGetModuleByAddress(2).get());
}

void ModuleCollection_Remove_UnknownAddress_ReturnsFalse()
{
    // Arrange
    MockBus bus;
    ModuleCollection collection(mockStorage, "test.ini");
    std::vector<std::unique_ptr<Module>> modules;
    modules.push_back(std::make_unique<MockModule>(bus, ModuleType::PushButton, 1, 0x0000));
    collection.Add(std::move(modules));

    // Act
    const bool result = collection.Remove(2);

    // Assert
    TEST_ASSERT_FALSE(result);
    TEST_ASSERT_EQUAL(1, collection.Count());
}

void ModuleCollection_Clear_RemovesModulesAndFile()
{
    // Arrange
    MockBus bus;
    MockStorage storage;
    ModuleCollection collection(storage, "test.ini");
    std::vector<std::unique_ptr<Module>> modules;
    modules.push_back(std::make_unique<MockModule>(bus, ModuleType::PushButton, 1, 0x0000));
    collection.Add(std::move(modules));

    // Act
    collection.Clear();

    // Assert
    TEST_ASSERT_EQUAL(0, collection.Count());
    ModuleCollection reloaded(storage, "test.ini");
    TEST_ASSERT_FALSE(reloaded.LoadFromFile([](ModuleType, uint8_t, uint16_t) -> std::unique_ptr<Module> { return nullptr; }));
}

// Real modules, so they have pins: an 8-button push button module and a (16-channel) dimmer
static std::unique_ptr<Module> CreateRealModule(MockBus& bus, ModuleType type, uint8_t address, uint16_t initialData)
{
    return ModuleFactory::CreateModule(bus, type, address, initialData);
}

static std::string PinName(const ModuleCollection& collection, uint8_t address, PinDirection direction, size_t index)
{
    return std::string(collection.TryGetModuleByAddress(address)->GetPin(direction, index).lock()->GetName());
}

static std::string ModuleName(const ModuleCollection& collection, uint8_t address)
{
    return std::string(collection.TryGetModuleByAddress(address)->GetName());
}

static std::string ReadFile(MockStorage& storage, std::string_view name)
{
    std::string content;
    storage.ReadFileInChunks(name, [&](const char* chunk, size_t size) { content.append(chunk, size); return true; });
    return content;
}

void ModuleCollection_LoadFromFile_AppliesPinNames()
{
    // Arrange: names before and after InitialData, an unknown pin and an invalid name
    MockBus bus;
    MockStorage storage;
    storage.AddTestFile("modules.ini",
        "[Module]\nType=PushButton\nAddress=3\nOutput.7=Front door\nInitialData=8000\nOutput.0=Hall\nOutput.9=Nowhere\nOutput.1=Bad,name\n\n"
        "[Module]\nType=Dimmer\nAddress=4\nInitialData=0000\nInput.0=Living\n");
    ModuleCollection collection(storage, "modules.ini");

    // Act
    TEST_ASSERT_TRUE(collection.LoadFromFile([&](ModuleType type, uint8_t address, uint16_t initialData) { return CreateRealModule(bus, type, address, initialData); }));

    // Assert
    TEST_ASSERT_EQUAL(2, collection.Count());
    TEST_ASSERT_EQUAL_STRING("Hall", PinName(collection, 3, PinDirection::Output, 0).c_str());
    TEST_ASSERT_EQUAL_STRING("", PinName(collection, 3, PinDirection::Output, 1).c_str());
    TEST_ASSERT_EQUAL_STRING("Front door", PinName(collection, 3, PinDirection::Output, 7).c_str());
    TEST_ASSERT_EQUAL_STRING("Living", PinName(collection, 4, PinDirection::Input, 0).c_str());
}

void ModuleCollection_LoadFromFile_AppliesModuleNames()
{
    // Arrange: a name before and after InitialData, an invalid name, and no name at all as older firmware writes it
    MockBus bus;
    MockStorage storage;
    storage.AddTestFile("modules.ini",
        "[Module]\nName=Hall buttons\nType=PushButton\nAddress=3\nInitialData=8000\n\n"
        "[Module]\nType=Dimmer\nAddress=4\nInitialData=0000\nName=Fuse box\n\n"
        "[Module]\nType=Dimmer\nAddress=5\nInitialData=0000\nName=Bad,name\n\n"
        "[Module]\nType=Dimmer\nAddress=6\nInitialData=0000\n");
    ModuleCollection collection(storage, "modules.ini");

    // Act
    TEST_ASSERT_TRUE(collection.LoadFromFile([&](ModuleType type, uint8_t address, uint16_t initialData) { return CreateRealModule(bus, type, address, initialData); }));

    // Assert
    TEST_ASSERT_EQUAL(4, collection.Count());
    TEST_ASSERT_EQUAL_STRING("Hall buttons", ModuleName(collection, 3).c_str());
    TEST_ASSERT_EQUAL_STRING("Fuse box", ModuleName(collection, 4).c_str());
    TEST_ASSERT_EQUAL_STRING("", ModuleName(collection, 5).c_str());
    TEST_ASSERT_EQUAL_STRING("", ModuleName(collection, 6).c_str());
}

void ModuleCollection_Update_NamesTheModule()
{
    // Arrange
    MockBus bus;
    MockStorage storage;
    storage.AddTestFile("modules.ini", "[Module]\nType=Dimmer\nAddress=4\nInitialData=0000\n");
    ModuleCollection collection(storage, "modules.ini");
    collection.LoadFromFile([&](ModuleType type, uint8_t address, uint16_t initialData) { return CreateRealModule(bus, type, address, initialData); });

    // Act & Assert: named together with a pin
    TEST_ASSERT_EQUAL(UpdateModuleStatus::NoError, collection.Update(4, "Fuse box", {{ .Direction = PinDirection::Input, .Index = 0, .Name = "Living" }}));
    TEST_ASSERT_EQUAL_STRING("[Module]\nType=Dimmer\nAddress=4\nInitialData=0000\nName=Fuse box\nInput.0=Living\n", ReadFile(storage, "modules.ini").c_str());

    // Without a module name, it keeps the one it has
    TEST_ASSERT_EQUAL(UpdateModuleStatus::NoError, collection.Update(4, std::nullopt, {{ .Direction = PinDirection::Input, .Index = 0, .Name = "" }}));
    TEST_ASSERT_EQUAL_STRING("[Module]\nType=Dimmer\nAddress=4\nInitialData=0000\nName=Fuse box\n", ReadFile(storage, "modules.ini").c_str());

    // An empty name clears it
    TEST_ASSERT_EQUAL(UpdateModuleStatus::NoError, collection.Update(4, "", {}));
    TEST_ASSERT_EQUAL_STRING("[Module]\nType=Dimmer\nAddress=4\nInitialData=0000\n", ReadFile(storage, "modules.ini").c_str());
}

void ModuleCollection_Update_NamesAndSaves()
{
    // Arrange
    MockBus bus;
    MockStorage storage;
    storage.AddTestFile("modules.ini", "[Module]\nType=Dimmer\nAddress=4\nInitialData=0000\nInput.1=Kitchen\n");
    ModuleCollection collection(storage, "modules.ini");
    collection.LoadFromFile([&](ModuleType type, uint8_t address, uint16_t initialData) { return CreateRealModule(bus, type, address, initialData); });

    // Act: name one, clear another
    const auto status = collection.Update(4, std::nullopt, {
        { .Direction = PinDirection::Input, .Index = 0, .Name = "Living" },
        { .Direction = PinDirection::Input, .Index = 1, .Name = "" },
    });

    // Assert
    TEST_ASSERT_EQUAL(UpdateModuleStatus::NoError, status);
    TEST_ASSERT_EQUAL_STRING("[Module]\nType=Dimmer\nAddress=4\nInitialData=0000\nInput.0=Living\n", ReadFile(storage, "modules.ini").c_str());

    ModuleCollection reloaded(storage, "modules.ini");
    reloaded.LoadFromFile([&](ModuleType type, uint8_t address, uint16_t initialData) { return CreateRealModule(bus, type, address, initialData); });
    TEST_ASSERT_EQUAL_STRING("Living", PinName(reloaded, 4, PinDirection::Input, 0).c_str());
    TEST_ASSERT_EQUAL_STRING("", PinName(reloaded, 4, PinDirection::Input, 1).c_str());
}

void ModuleCollection_Update_InvalidUpdate_ChangesNothing()
{
    // Arrange
    MockBus bus;
    MockStorage storage;
    storage.AddTestFile("modules.ini", "[Module]\nType=Dimmer\nAddress=4\nInitialData=0000\n");
    ModuleCollection collection(storage, "modules.ini");
    collection.LoadFromFile([&](ModuleType type, uint8_t address, uint16_t initialData) { return CreateRealModule(bus, type, address, initialData); });

    // Act & Assert: the first update is fine, but the second is not, so neither happens
    TEST_ASSERT_EQUAL(UpdateModuleStatus::PinIndexOutOfRange, collection.Update(4, std::nullopt, {
        { .Direction = PinDirection::Input, .Index = 0, .Name = "Living" },
        { .Direction = PinDirection::Output, .Index = 0, .Name = "Dimmers have no outputs" },
    }));
    TEST_ASSERT_EQUAL(UpdateModuleStatus::InvalidPinName, collection.Update(4, std::nullopt, {
        { .Direction = PinDirection::Input, .Index = 0, .Name = "Living" },
        { .Direction = PinDirection::Input, .Index = 1, .Name = "Kitchen, left" },
    }));
    TEST_ASSERT_EQUAL(UpdateModuleStatus::InvalidModuleName, collection.Update(4, "Fuse box, left", {
        { .Direction = PinDirection::Input, .Index = 0, .Name = "Living" },
    }));
    TEST_ASSERT_EQUAL(UpdateModuleStatus::PinIndexOutOfRange, collection.Update(4, "Fuse box", {
        { .Direction = PinDirection::Output, .Index = 0, .Name = "Dimmers have no outputs" },
    }));
    TEST_ASSERT_EQUAL(UpdateModuleStatus::UnknownModule, collection.Update(9, "Fuse box", {}));

    TEST_ASSERT_EQUAL_STRING("", ModuleName(collection, 4).c_str());

    TEST_ASSERT_EQUAL_STRING("", PinName(collection, 4, PinDirection::Input, 0).c_str());
    TEST_ASSERT_EQUAL_STRING("[Module]\nType=Dimmer\nAddress=4\nInitialData=0000\n", ReadFile(storage, "modules.ini").c_str());
}

void ModuleCollection_Update_SaveFails_RestoresNames()
{
    // Arrange
    MockBus bus;
    MockStorage storage;
    storage.AddTestFile("modules.ini", "[Module]\nType=Dimmer\nAddress=4\nInitialData=0000\nName=Fuse box\nInput.0=Living\n");
    ModuleCollection collection(storage, "modules.ini");
    collection.LoadFromFile([&](ModuleType type, uint8_t address, uint16_t initialData) { return CreateRealModule(bus, type, address, initialData); });
    storage.FailWrites = true;

    // Act
    const auto status = collection.Update(4, "Attic", {
        { .Direction = PinDirection::Input, .Index = 0, .Name = "First" },
        { .Direction = PinDirection::Input, .Index = 0, .Name = "Second" },
    });

    // Assert
    TEST_ASSERT_EQUAL(UpdateModuleStatus::FailedToStoreModules, status);
    TEST_ASSERT_EQUAL_STRING("Fuse box", ModuleName(collection, 4).c_str());
    TEST_ASSERT_EQUAL_STRING("Living", PinName(collection, 4, PinDirection::Input, 0).c_str());
}

constexpr char TemperatureModule[] = "[Module]\nType=PushButtonWithTemperature\nAddress=7\nInitialData=6000\n";

std::string LoadSettings(std::string_view fileContent)
{
    MockBus bus;
    MockStorage storage;
    storage.AddTestFile("modules.ini", std::string(fileContent));
    ModuleCollection collection(storage, "modules.ini");
    collection.LoadFromFile([&](ModuleType type, uint8_t address, uint16_t initialData) { return CreateRealModule(bus, type, address, initialData); });
    return collection.TryGetModuleByAddress(7)->FormatSettings();
}

void ModuleCollection_LoadFromFile_AppliesSettings()
{
    // Stored by firmware without settings
    TEST_ASSERT_EQUAL_STRING("TemperatureOffset:0", LoadSettings(TemperatureModule).c_str());

    // In any order
    TEST_ASSERT_EQUAL_STRING("TemperatureOffset:-1.5", LoadSettings(std::string(TemperatureModule) + "Settings=TemperatureOffset:-1.5\n").c_str());
    TEST_ASSERT_EQUAL_STRING("TemperatureOffset:2", LoadSettings("[Module]\nSettings=TemperatureOffset:2\nType=PushButtonWithTemperature\nAddress=7\nInitialData=6000\n").c_str());

    // Settings this firmware cannot use do not cost us the module
    TEST_ASSERT_EQUAL_STRING("TemperatureOffset:0", LoadSettings(std::string(TemperatureModule) + "Settings=TemperatureOffset:99\n").c_str());
    TEST_ASSERT_EQUAL_STRING("TemperatureOffset:0", LoadSettings(std::string(TemperatureModule) + "Settings=Unknown:1\n").c_str());
}

void ModuleCollection_Update_Settings_AppliesAndSaves()
{
    // Arrange
    MockBus bus;
    MockStorage storage;
    storage.AddTestFile("modules.ini", TemperatureModule);
    ModuleCollection collection(storage, "modules.ini");
    collection.LoadFromFile([&](ModuleType type, uint8_t address, uint16_t initialData) { return CreateRealModule(bus, type, address, initialData); });

    // Act & Assert
    TEST_ASSERT_EQUAL(UpdateModuleStatus::NoError, collection.Update(7, "Hall", {}, "TemperatureOffset:-1.5"));
    const std::string expected = std::string(TemperatureModule) + "Name=Hall\nSettings=TemperatureOffset:-1.5\n";
    TEST_ASSERT_EQUAL_STRING(expected.c_str(), ReadFile(storage, "modules.ini").c_str());
    TEST_ASSERT_EQUAL_STRING("TemperatureOffset:-1.5", LoadSettings(expected).c_str());

    // Naming a pin keeps the settings
    TEST_ASSERT_EQUAL(UpdateModuleStatus::NoError, collection.Update(7, std::nullopt, {{ .Direction = PinDirection::Output, .Index = 0, .Name = "Door" }}));
    TEST_ASSERT_EQUAL_STRING((expected + "Output.0=Door\n").c_str(), ReadFile(storage, "modules.ini").c_str());
}

void ModuleCollection_Update_InvalidSettings_ChangesNothing()
{
    // Arrange
    MockBus bus;
    MockStorage storage;
    const std::string content = std::string(TemperatureModule) + "Settings=TemperatureOffset:1\n\n[Module]\nType=Dimmer\nAddress=4\nInitialData=0000\n";
    storage.AddTestFile("modules.ini", content);
    ModuleCollection collection(storage, "modules.ini");
    collection.LoadFromFile([&](ModuleType type, uint8_t address, uint16_t initialData) { return CreateRealModule(bus, type, address, initialData); });

    // Act & Assert: out of range, between two steps, unknown, and a module without settings
    for (const auto settings : { "TemperatureOffset:5.5", "TemperatureOffset:0.3", "TemperatureOffset:x", "Unknown:1" })
        TEST_ASSERT_EQUAL(UpdateModuleStatus::InvalidSettings, collection.Update(7, "Hall", {}, settings));
    TEST_ASSERT_EQUAL(UpdateModuleStatus::InvalidSettings, collection.Update(4, "Fuse box", {}, "TemperatureOffset:1"));

    // An invalid pin name keeps valid settings from being applied
    TEST_ASSERT_EQUAL(UpdateModuleStatus::InvalidPinName, collection.Update(7, std::nullopt, {{ .Direction = PinDirection::Output, .Index = 0, .Name = "a,b" }}, "TemperatureOffset:2"));

    TEST_ASSERT_EQUAL_STRING("", ModuleName(collection, 7).c_str());
    TEST_ASSERT_EQUAL_STRING("", ModuleName(collection, 4).c_str());
    TEST_ASSERT_EQUAL_STRING("TemperatureOffset:1", collection.TryGetModuleByAddress(7)->FormatSettings().c_str());
    TEST_ASSERT_EQUAL_STRING(content.c_str(), ReadFile(storage, "modules.ini").c_str());
}

void ModuleCollection_Update_SaveFails_RestoresSettings()
{
    // Arrange
    MockBus bus;
    MockStorage storage;
    storage.AddTestFile("modules.ini", std::string(TemperatureModule) + "Settings=TemperatureOffset:1\n");
    ModuleCollection collection(storage, "modules.ini");
    collection.LoadFromFile([&](ModuleType type, uint8_t address, uint16_t initialData) { return CreateRealModule(bus, type, address, initialData); });
    storage.FailWrites = true;

    // Act
    const auto status = collection.Update(7, std::nullopt, {}, "TemperatureOffset:-2");

    // Assert
    TEST_ASSERT_EQUAL(UpdateModuleStatus::FailedToStoreModules, status);
    TEST_ASSERT_EQUAL_STRING("TemperatureOffset:1", collection.TryGetModuleByAddress(7)->FormatSettings().c_str());
}

void ModuleCollection_DescribeNotAnswering_ListsThemUntilTheyAnswerAgain()
{
    // Arrange
    MockStorage storage;
    MockBus silentBus; // No responses queued: every poll fails
    MockBus answeringBus;
    ModuleCollection collection(storage, "test.ini");
    std::vector<std::unique_ptr<Module>> modules;
    modules.push_back(ModuleFactory::CreateModule(silentBus, ModuleType::Relais, 11, 4));
    modules.push_back(std::make_unique<MockModule>(answeringBus, ModuleType::PushButton, 12, 0)); // Always answers
    modules.push_back(ModuleFactory::CreateModule(silentBus, ModuleType::Relais, 13, 4));
    collection.Add(std::move(modules));

    // Assert: a module is not reported before it is polled
    TEST_ASSERT_EQUAL_STRING("none", collection.DescribeNotAnswering().c_str());

    // Act
    for (uint16_t tick = 0; tick < 512; tick++)
        for (const auto& module : collection)
            module->Tick(tick);

    // Assert
    TEST_ASSERT_EQUAL_STRING("A11, A13", collection.DescribeNotAnswering().c_str());

    // Act: one successful poll of A11
    silentBus.QueueResponse({ .Success = true });
    collection.TryGetModuleByAddress(11)->Tick(128 - 11);

    // Assert
    TEST_ASSERT_EQUAL_STRING("A13", collection.DescribeNotAnswering().c_str());
}

void ModuleCollection_DescribeNotAnswering_IgnoresAFewFailedPolls()
{
    // Arrange
    MockStorage storage;
    MockBus bus;
    ModuleCollection collection(storage, "test.ini");
    std::vector<std::unique_ptr<Module>> modules;
    modules.push_back(ModuleFactory::CreateModule(bus, ModuleType::Relais, 11, 4));
    collection.Add(std::move(modules));
    const auto module = collection.TryGetModuleByAddress(11);

    // Act: address + tick is a multiple of 128, so every tick polls
    for (int i = 0; i < 3; i++)
        module->Tick(128 - 11);

    // Assert
    TEST_ASSERT_EQUAL_STRING("none", collection.DescribeNotAnswering().c_str());

    // Act
    module->Tick(128 - 11);

    // Assert
    TEST_ASSERT_EQUAL_STRING("A11", collection.DescribeNotAnswering().c_str());
}

namespace
{
    constexpr uint8_t RemoteAddress = 9;
    constexpr char RemoteModule[] = "[Module]\nType=PushButtonWithIr\nAddress=9\nInitialData=0000\n";
    constexpr char TwoRemoteKeys[] = "[Module]\nType=PushButtonWithIr\nAddress=9\nInitialData=0000\nRemoteKey.6=F8111\nRemoteKey.7=F8333\nOutput.6=Volume up\n";

    struct RemoteFixture
    {
        MockBus Bus;
        MockStorage Storage;
        ModuleCollection Collection { Storage, "modules.ini" };

        explicit RemoteFixture(std::string_view fileContent)
        {
            Storage.AddTestFile("modules.ini", std::string(fileContent));
            Collection.LoadFromFile([&](ModuleType type, uint8_t address, uint16_t initialData) { return CreateRealModule(Bus, type, address, initialData); });
        }

        PushButtonIrModule& Module() const { return *PushButtonIrModule::TryCast(Collection.TryGetModuleByAddress(RemoteAddress).get()); }
        size_t OutputCount() const { return Module().GetPinCount(PinDirection::Output); }
        std::string File() { return ReadFile(Storage, "modules.ini"); }

        // `first` holds the first 4 lengths, in reverse, and `last` the only one after that
        void Receive(uint16_t first, uint16_t last)
        {
            for (const uint16_t data : { (uint16_t)0x1000, first, last, (uint16_t)0, (uint16_t)0 })
                Bus.QueueResponse({ .Success = true, .RespondedWithTypeAndData = true, .Data = data });
            Module().Process();
            Module().Process();
        }
    };
}

void ModuleCollection_LoadFromFile_LoadsTheRemoteKeys()
{
    RemoteFixture fixture(TwoRemoteKeys);

    TEST_ASSERT_EQUAL(8, fixture.OutputCount());
    TEST_ASSERT_EQUAL_STRING("F8333", fixture.Module().GetRemoteKey(7)->Format().c_str());
    TEST_ASSERT_EQUAL_STRING("Volume up", PinName(fixture.Collection, RemoteAddress, PinDirection::Output, 6).c_str());
}

void ModuleCollection_LoadFromFile_RemoteKeyWithoutValidCode_KeepsItsOutput()
{
    RemoteFixture fixture(std::string(RemoteModule) + "RemoteKey.6=\nRemoteKey.7=damaged\n");

    TEST_ASSERT_EQUAL(8, fixture.OutputCount());
    TEST_ASSERT_FALSE(fixture.Module().GetRemoteKey(6).has_value());
    TEST_ASSERT_FALSE(fixture.Module().GetRemoteKey(7).has_value());
}

void ModuleCollection_LearnRemoteKey_StoresTheKeyThatIsPressed()
{
    // Arrange
    RemoteFixture fixture(RemoteModule);
    TEST_ASSERT_EQUAL(RemoteKeyStatus::WaitingForKey, fixture.Collection.LearnRemoteKey(RemoteAddress).Status);
    TEST_ASSERT_EQUAL(RemoteKeyStatus::WaitingForKey, fixture.Collection.LearnRemoteKey(RemoteAddress).Status);
    fixture.Receive(0x118F, 1);

    // Act
    const auto result = fixture.Collection.LearnRemoteKey(RemoteAddress);

    // Assert
    TEST_ASSERT_EQUAL(RemoteKeyStatus::NoError, result.Status);
    TEST_ASSERT_EQUAL(6, result.Output);
    TEST_ASSERT_EQUAL(7, fixture.OutputCount());
    TEST_ASSERT_EQUAL_STRING((std::string(RemoteModule) + "RemoteKey.6=F8111\n").c_str(), fixture.File().c_str());

    // The next one waits for a new key
    TEST_ASSERT_EQUAL(RemoteKeyStatus::WaitingForKey, fixture.Collection.LearnRemoteKey(RemoteAddress).Status);
}

void ModuleCollection_LearnRemoteKey_AlreadyLearned_Fails()
{
    RemoteFixture fixture(TwoRemoteKeys);
    fixture.Collection.LearnRemoteKey(RemoteAddress);
    fixture.Receive(0x338F, 3);

    const auto result = fixture.Collection.LearnRemoteKey(RemoteAddress);

    TEST_ASSERT_EQUAL(RemoteKeyStatus::AlreadyLearned, result.Status);
    TEST_ASSERT_EQUAL(7, result.Output);
    TEST_ASSERT_EQUAL(8, fixture.OutputCount());
}

void ModuleCollection_LearnRemoteKey_WithOutput_ReplacesItsKey()
{
    RemoteFixture fixture(TwoRemoteKeys);
    fixture.Collection.LearnRemoteKey(RemoteAddress, 6);
    fixture.Receive(0x668F, 6);

    const auto result = fixture.Collection.LearnRemoteKey(RemoteAddress, 6);

    TEST_ASSERT_EQUAL(RemoteKeyStatus::NoError, result.Status);
    TEST_ASSERT_EQUAL(6, result.Output);
    TEST_ASSERT_EQUAL_STRING("[Module]\nType=PushButtonWithIr\nAddress=9\nInitialData=0000\nRemoteKey.6=F8666\nRemoteKey.7=F8333\nOutput.6=Volume up\n", fixture.File().c_str());
}

void ModuleCollection_LearnRemoteKey_SaveFails_ChangesNothing()
{
    RemoteFixture fixture(RemoteModule);
    fixture.Collection.LearnRemoteKey(RemoteAddress);
    fixture.Receive(0x118F, 1);
    fixture.Storage.FailWrites = true;

    TEST_ASSERT_EQUAL(RemoteKeyStatus::FailedToStoreModules, fixture.Collection.LearnRemoteKey(RemoteAddress).Status);
    TEST_ASSERT_EQUAL(6, fixture.OutputCount());
}

void ModuleCollection_LearnRemoteKey_Impossible_Fails()
{
    RemoteFixture fixture(std::string(TwoRemoteKeys) + "\n[Module]\nType=PushButton\nAddress=3\nInitialData=8000\n");

    TEST_ASSERT_EQUAL(RemoteKeyStatus::UnknownModule, fixture.Collection.LearnRemoteKey(1).Status);
    TEST_ASSERT_EQUAL(RemoteKeyStatus::NoIrReceiver, fixture.Collection.LearnRemoteKey(3).Status);
    TEST_ASSERT_EQUAL(RemoteKeyStatus::OutputOutOfRange, fixture.Collection.LearnRemoteKey(RemoteAddress, 5).Status);
    TEST_ASSERT_EQUAL(RemoteKeyStatus::OutputOutOfRange, fixture.Collection.LearnRemoteKey(RemoteAddress, 8).Status);

    for (uint8_t output = 6; output < 6 + PushButtonIrModule::MaxRemoteKeys; output++)
        fixture.Module().SetRemoteKey(output, IrCode::TryParse("F8111"));
    TEST_ASSERT_EQUAL(RemoteKeyStatus::TooManyKeys, fixture.Collection.LearnRemoteKey(RemoteAddress).Status);
}

void ModuleCollection_StopLearning_DropsTheCapturedCode()
{
    RemoteFixture fixture(RemoteModule);
    fixture.Collection.LearnRemoteKey(RemoteAddress);
    fixture.Receive(0x118F, 1);

    fixture.Collection.StopLearning(RemoteAddress);

    TEST_ASSERT_EQUAL(RemoteKeyStatus::WaitingForKey, fixture.Collection.LearnRemoteKey(RemoteAddress).Status);
}

void ModuleCollection_ForgetRemoteKey_KeepsTheOutputOfTheOthers()
{
    RemoteFixture fixture(TwoRemoteKeys);

    TEST_ASSERT_EQUAL(RemoteKeyStatus::NoError, fixture.Collection.ForgetRemoteKey(RemoteAddress, 6));
    TEST_ASSERT_EQUAL_STRING((std::string(RemoteModule) + "RemoteKey.6=\nRemoteKey.7=F8333\n").c_str(), fixture.File().c_str());

    TEST_ASSERT_EQUAL(RemoteKeyStatus::NoError, fixture.Collection.ForgetRemoteKey(RemoteAddress, 7));
    TEST_ASSERT_EQUAL_STRING(RemoteModule, fixture.File().c_str());
    TEST_ASSERT_EQUAL(6, fixture.OutputCount());
}

void ModuleCollection_ForgetRemoteKey_StillConnected_Fails()
{
    RemoteFixture fixture(TwoRemoteKeys);
    const auto input = PinFactory::CreateInputPin<DigitalValue>();
    Pin::Connect(input, fixture.Module().GetPin(PinDirection::Output, 7));

    TEST_ASSERT_EQUAL(RemoteKeyStatus::StillConnected, fixture.Collection.ForgetRemoteKey(RemoteAddress, 7));
    TEST_ASSERT_EQUAL(RemoteKeyStatus::OutputOutOfRange, fixture.Collection.ForgetRemoteKey(RemoteAddress, 5));
    TEST_ASSERT_EQUAL_STRING(TwoRemoteKeys, fixture.File().c_str());
}

void ModuleCollection_ForgetRemoteKey_SaveFails_RestoresTheKey()
{
    RemoteFixture fixture(std::string(RemoteModule) + "RemoteKey.6=F8111\nOutput.6=Volume up\n");
    fixture.Storage.FailWrites = true;

    TEST_ASSERT_EQUAL(RemoteKeyStatus::FailedToStoreModules, fixture.Collection.ForgetRemoteKey(RemoteAddress, 6));
    TEST_ASSERT_EQUAL_STRING("F8111", fixture.Module().GetRemoteKey(6)->Format().c_str());
    TEST_ASSERT_EQUAL_STRING("Volume up", PinName(fixture.Collection, RemoteAddress, PinDirection::Output, 6).c_str());
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(ModuleCollection_LoadFromFile_AppliesPinNames);
    RUN_TEST(ModuleCollection_LoadFromFile_AppliesModuleNames);
    RUN_TEST(ModuleCollection_Update_NamesTheModule);
    RUN_TEST(ModuleCollection_Update_NamesAndSaves);
    RUN_TEST(ModuleCollection_Update_InvalidUpdate_ChangesNothing);
    RUN_TEST(ModuleCollection_Update_SaveFails_RestoresNames);
    RUN_TEST(ModuleCollection_LoadFromFile_AppliesSettings);
    RUN_TEST(ModuleCollection_Update_Settings_AppliesAndSaves);
    RUN_TEST(ModuleCollection_Update_InvalidSettings_ChangesNothing);
    RUN_TEST(ModuleCollection_Update_SaveFails_RestoresSettings);
    
    RUN_TEST(ModuleCollection_Constructor_FileMissing_InitializesEmpty);
    RUN_TEST(ModuleCollection_Constructor_FileWithContent_LoadsModules);
    RUN_TEST(ModuleCollection_Add_AddsSingleModule);
    RUN_TEST(ModuleCollection_Add_AddsMultipleModules);
    RUN_TEST(ModuleCollection_TryGetModuleByAddress_ReturnsModuleIfExists);
    RUN_TEST(ModuleCollection_TryGetModuleByAddress_ReturnsNullIfNotExists);
    RUN_TEST(ModuleCollection_Iterator_IteratesAllModules);
    RUN_TEST(ModuleCollection_Add_AppendsToExistingModules);
    RUN_TEST(ModuleCollection_Remove_RemovesModuleAndSaves);
    RUN_TEST(ModuleCollection_Remove_UnknownAddress_ReturnsFalse);
    RUN_TEST(ModuleCollection_Clear_RemovesModulesAndFile);
    RUN_TEST(ModuleCollection_DescribeNotAnswering_ListsThemUntilTheyAnswerAgain);
    RUN_TEST(ModuleCollection_DescribeNotAnswering_IgnoresAFewFailedPolls);
    RUN_TEST(ModuleCollection_LoadFromFile_LoadsTheRemoteKeys);
    RUN_TEST(ModuleCollection_LoadFromFile_RemoteKeyWithoutValidCode_KeepsItsOutput);
    RUN_TEST(ModuleCollection_LearnRemoteKey_StoresTheKeyThatIsPressed);
    RUN_TEST(ModuleCollection_LearnRemoteKey_AlreadyLearned_Fails);
    RUN_TEST(ModuleCollection_LearnRemoteKey_WithOutput_ReplacesItsKey);
    RUN_TEST(ModuleCollection_LearnRemoteKey_SaveFails_ChangesNothing);
    RUN_TEST(ModuleCollection_LearnRemoteKey_Impossible_Fails);
    RUN_TEST(ModuleCollection_StopLearning_DropsTheCapturedCode);
    RUN_TEST(ModuleCollection_ForgetRemoteKey_KeepsTheOutputOfTheOthers);
    RUN_TEST(ModuleCollection_ForgetRemoteKey_StillConnected_Fails);
    RUN_TEST(ModuleCollection_ForgetRemoteKey_SaveFails_RestoresTheKey);
    
    return UNITY_END();
}
