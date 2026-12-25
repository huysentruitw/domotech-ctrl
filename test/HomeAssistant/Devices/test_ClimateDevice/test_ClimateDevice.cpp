#include <unity.h>
#include <cstring>
#include <memory>
#include <string>

#include <Devices/ClimateDevice.h>
#include <Filters/ClimateFilter.h>
#include <PinFactory.h>
#include "../../Mocks/MockEventBus.h"

void setUp(void)
{
}

void tearDown(void)
{
}

static std::string FindState(const StateMessageList& list, const char* topic)
{
    for (size_t i = 0; i < list.Count(); i++)
    {
        if (strcmp(list[i].Topic, topic) == 0)
            return list[i].Payload;
    }
    return "<missing>";
}

void ClimateDevice_Constructor_SetsId()
{
    // Arrange & Act
    auto filter = std::make_shared<ClimateFilter>("test-climate");
    auto eventBus = std::make_shared<MockEventBus>();
    ClimateDevice device("my-climate", filter, eventBus);

    // Assert
    TEST_ASSERT_EQUAL_STRING("my-climate", device.GetId().data());
}

void ClimateDevice_BuildDiscoveryTopic_ReturnsValidTopic()
{
    // Arrange
    auto filter = std::make_shared<ClimateFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    ClimateDevice device("my-climate", filter, eventBus);
    char buffer[64];

    // Act
    bool result = device.BuildDiscoveryTopic(buffer, sizeof(buffer));

    // Assert
    TEST_ASSERT_TRUE(result);
    TEST_ASSERT_EQUAL_STRING("homeassistant/climate/my-climate/config", buffer);
}

void ClimateDevice_BuildDiscoveryPayload_HasPresetsAndFitsALongId()
{
    // Arrange
    auto filter = std::make_shared<ClimateFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    ClimateDevice device("living_room_ground_floor_south", filter, eventBus);
    char buffer[IDevice::MaxDiscoveryPayloadSize];

    // Act
    bool result = device.BuildDiscoveryPayload(buffer, sizeof(buffer));

    // Assert
    TEST_ASSERT_TRUE(result);
    TEST_ASSERT_NOT_NULL(strstr(buffer, "\"modes\": [\"off\",\"heat\"]"));
    TEST_ASSERT_NOT_NULL(strstr(buffer, "\"preset_modes\": [\"day\",\"night\"]"));
    TEST_ASSERT_NOT_NULL(strstr(buffer, "\"preset_mode_command_topic\": \"domo/dev/living_room_ground_floor_south/preset/set\""));
    TEST_ASSERT_NOT_NULL(strstr(buffer, "\"action_topic\": \"domo/dev/living_room_ground_floor_south/action\""));
    TEST_ASSERT_NOT_NULL(strstr(buffer, "\"min_temp\": 5,"));
}

void ClimateDevice_BuildDiscoveryPayload_TooSmallBuffer_Fails()
{
    // Arrange
    auto filter = std::make_shared<ClimateFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    ClimateDevice device("my-climate", filter, eventBus);
    char buffer[128];

    // Act & Assert
    TEST_ASSERT_FALSE(device.BuildDiscoveryPayload(buffer, sizeof(buffer)));
}

void ClimateDevice_BuildStateMessages_DescribesTheThermostat()
{
    // Arrange
    auto filter = std::make_shared<ClimateFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    ClimateDevice device("room", filter, eventBus);
    auto sensor = PinFactory::CreateOutputPin<TemperatureValue>();
    StateMessageList list;

    // Act
    TEST_ASSERT_TRUE(device.BuildStateMessages(list));

    // Assert
    TEST_ASSERT_EQUAL(5, list.Count());
    TEST_ASSERT_EQUAL_STRING("None", FindState(list, "domo/dev/room/temp/current").c_str());
    TEST_ASSERT_EQUAL_STRING("heat", FindState(list, "domo/dev/room/mode").c_str());
    TEST_ASSERT_EQUAL_STRING("day", FindState(list, "domo/dev/room/preset").c_str());
    TEST_ASSERT_EQUAL_STRING("21.0", FindState(list, "domo/dev/room/temp").c_str());
    TEST_ASSERT_EQUAL_STRING("idle", FindState(list, "domo/dev/room/action").c_str());

    // Act
    sensor->SetState(TemperatureValue(19.5f));
    Pin::Connect(filter->GetPin(PinDirection::Input, 0), sensor);
    list.Clear();
    device.BuildStateMessages(list);

    // Assert
    TEST_ASSERT_EQUAL_STRING("19.5", FindState(list, "domo/dev/room/temp/current").c_str());
    TEST_ASSERT_EQUAL_STRING("heating", FindState(list, "domo/dev/room/action").c_str());
}

void ClimateDevice_BuildStateMessages_Off_HasNoPreset()
{
    // Arrange
    auto filter = std::make_shared<ClimateFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    ClimateDevice device("room", filter, eventBus);
    filter->SetMode(ClimateMode::Off);
    StateMessageList list;

    // Act
    device.BuildStateMessages(list);

    // Assert
    TEST_ASSERT_EQUAL_STRING("off", FindState(list, "domo/dev/room/mode").c_str());
    TEST_ASSERT_EQUAL_STRING("none", FindState(list, "domo/dev/room/preset").c_str());
    TEST_ASSERT_EQUAL_STRING("7.0", FindState(list, "domo/dev/room/temp").c_str());
    TEST_ASSERT_EQUAL_STRING("off", FindState(list, "domo/dev/room/action").c_str());
}

void ClimateDevice_ProcessCommand_ControlsTheFilter()
{
    // Arrange
    auto filter = std::make_shared<ClimateFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    ClimateDevice device("room", filter, eventBus);

    // Act & Assert
    device.ProcessCommand("preset/set", "night");
    TEST_ASSERT_EQUAL(ClimatePreset::Night, filter->GetPreset());

    device.ProcessCommand("temp/set", "22.5");
    TEST_ASSERT_EQUAL_FLOAT(22.5f, filter->GetTargetTemperature());

    device.ProcessCommand("temp/set", "warm");
    TEST_ASSERT_EQUAL_FLOAT(22.5f, filter->GetTargetTemperature());

    device.ProcessCommand("mode/set", "off");
    TEST_ASSERT_EQUAL(ClimateMode::Off, filter->GetMode());

    device.ProcessCommand("mode/set", "heat");
    TEST_ASSERT_EQUAL(ClimateMode::Heat, filter->GetMode());
    TEST_ASSERT_EQUAL_FLOAT(17.0f, filter->GetTargetTemperature());
}

void ClimateDevice_StateChanges_QueuePublishState()
{
    // Arrange
    auto filter = std::make_shared<ClimateFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    ClimateDevice device("room", filter, eventBus);
    device.SubscribeToStateChanges();
    eventBus->ClearEvents();

    // Act
    filter->SetPreset(ClimatePreset::Night);

    // Assert
    TEST_ASSERT_EQUAL(1, eventBus->GetEventCount());
    TEST_ASSERT_EQUAL(BridgeEvent::Type::PublishState, eventBus->GetLastEvent().GetType());
}

void ClimateDevice_IsAvailable_FollowsTheModuleOfTheValve()
{
    // Arrange
    auto filter = std::make_shared<ClimateFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    ClimateDevice device("room", filter, eventBus);
    auto sensor = PinFactory::CreateOutputPin<TemperatureValue>();
    auto valve = PinFactory::CreateInputPin<DigitalValue>();
    Pin::Connect(filter->GetPin(PinDirection::Input, 0), sensor);
    Pin::Connect(valve, filter->GetValveOutputPin());

    // Act & Assert: without a temperature, the thermostat itself shows that it is unknown
    sensor->SetReachable(false);
    TEST_ASSERT_TRUE(device.IsAvailable());

    valve->SetReachable(false);
    TEST_ASSERT_FALSE(device.IsAvailable());
}

void ClimateDevice_BuildDiscoveryPayload_FitsTheLongestName()
{
    // Arrange
    auto filter = std::make_shared<ClimateFilter>("living_room_ground_floor_south");
    filter->SetName(std::string(64, '"')); // Escaped, so it takes twice the room
    auto eventBus = std::make_shared<MockEventBus>();
    ClimateDevice device("living_room_ground_floor_south", filter, eventBus);
    char buffer[IDevice::MaxDiscoveryPayloadSize];

    // Act
    const bool result = device.BuildDiscoveryPayload(buffer, sizeof(buffer));

    // Assert
    TEST_ASSERT_TRUE(result);
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(ClimateDevice_Constructor_SetsId);
    RUN_TEST(ClimateDevice_BuildDiscoveryTopic_ReturnsValidTopic);
    RUN_TEST(ClimateDevice_BuildDiscoveryPayload_HasPresetsAndFitsALongId);
    RUN_TEST(ClimateDevice_BuildDiscoveryPayload_TooSmallBuffer_Fails);
    RUN_TEST(ClimateDevice_BuildStateMessages_DescribesTheThermostat);
    RUN_TEST(ClimateDevice_BuildStateMessages_Off_HasNoPreset);
    RUN_TEST(ClimateDevice_ProcessCommand_ControlsTheFilter);
    RUN_TEST(ClimateDevice_StateChanges_QueuePublishState);
    RUN_TEST(ClimateDevice_IsAvailable_FollowsTheModuleOfTheValve);
    RUN_TEST(ClimateDevice_BuildDiscoveryPayload_FitsTheLongestName);

    return UNITY_END();
}
