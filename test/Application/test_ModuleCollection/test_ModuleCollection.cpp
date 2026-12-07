#include <unity.h>
#include <memory>
#include <vector>

#include <ModuleCollection.h>
#include <Module.h>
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

int main()
{
    UNITY_BEGIN();
    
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
    
    return UNITY_END();
}
