#include <unity.h>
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

        bool RegisterAsDevice(std::weak_ptr<Filter> filter) noexcept override
        {
            Registered.emplace_back(filter.lock()->GetId());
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

int main(int argc, char** argv)
{
    UNITY_BEGIN();

    RUN_TEST(Start_LoadsAndRegistersFilters);
    RUN_TEST(RemoveFilter_RemovesItFromFileAndBridge);
    RUN_TEST(RemoveFilter_DisconnectsItsModulePins);
    RUN_TEST(CreateFilter_OnPinsInUse_Fails);
    RUN_TEST(RemoveFilter_Unknown_ReturnsUnknownFilter);
    RUN_TEST(RemoveFilter_Twice_SecondIsUnknown);
    RUN_TEST(RemoveFilter_Last_RemovesFile);

    return UNITY_END();
}
