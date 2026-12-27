#include <unity.h>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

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

static std::string FindState(const std::vector<StateMessage>& messages, std::string_view topic)
{
    for (const auto& message : messages)
    {
        if (message.Topic == topic)
            return message.Payload;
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

    // Act
    const auto topic = device.BuildDiscoveryTopic();

    // Assert
    TEST_ASSERT_EQUAL_STRING("homeassistant/climate/my-climate/config", topic.c_str());
}

void ClimateDevice_BuildDiscoveryPayload_HasPresets()
{
    // Arrange
    auto filter = std::make_shared<ClimateFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    ClimateDevice device("living_room_ground_floor_south", filter, eventBus);

    // Act
    const auto payload = device.BuildDiscoveryPayload();

    // Assert
    TEST_ASSERT_NOT_NULL(strstr(payload.c_str(), "\"modes\": [\"off\",\"heat\",\"auto\"]"));
    TEST_ASSERT_NOT_NULL(strstr(payload.c_str(), "\"preset_modes\": [\"day\",\"night\"]"));
    TEST_ASSERT_NOT_NULL(strstr(payload.c_str(), "\"preset_mode_command_topic\": \"domo/dev/living_room_ground_floor_south/preset/set\""));
    TEST_ASSERT_NOT_NULL(strstr(payload.c_str(), "\"action_topic\": \"domo/dev/living_room_ground_floor_south/action\""));
    TEST_ASSERT_NOT_NULL(strstr(payload.c_str(), "\"min_temp\": 5,"));
}

void ClimateDevice_BuildStateMessages_DescribesTheThermostat()
{
    // Arrange
    auto filter = std::make_shared<ClimateFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    ClimateDevice device("room", filter, eventBus);
    auto sensor = PinFactory::CreateOutputPin<TemperatureValue>();

    // Act
    auto messages = device.BuildStateMessages();

    // Assert
    TEST_ASSERT_EQUAL(5, messages.size());
    TEST_ASSERT_EQUAL_STRING("None", FindState(messages, "domo/dev/room/temp/current").c_str());
    TEST_ASSERT_EQUAL_STRING("heat", FindState(messages, "domo/dev/room/mode").c_str());
    TEST_ASSERT_EQUAL_STRING("day", FindState(messages, "domo/dev/room/preset").c_str());
    TEST_ASSERT_EQUAL_STRING("21.0", FindState(messages, "domo/dev/room/temp").c_str());
    TEST_ASSERT_EQUAL_STRING("idle", FindState(messages, "domo/dev/room/action").c_str());

    // Act
    sensor->SetState(TemperatureValue(19.5f));
    Pin::Connect(filter->GetPin(PinDirection::Input, 0), sensor);
    messages = device.BuildStateMessages();

    // Assert
    TEST_ASSERT_EQUAL_STRING("19.5", FindState(messages, "domo/dev/room/temp/current").c_str());
    TEST_ASSERT_EQUAL_STRING("heating", FindState(messages, "domo/dev/room/action").c_str());
}

void ClimateDevice_BuildStateMessages_Off_HasNoPreset()
{
    // Arrange
    auto filter = std::make_shared<ClimateFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    ClimateDevice device("room", filter, eventBus);
    filter->SetMode(ClimateMode::Off);

    // Act
    const auto messages = device.BuildStateMessages();

    // Assert
    TEST_ASSERT_EQUAL_STRING("off", FindState(messages, "domo/dev/room/mode").c_str());
    TEST_ASSERT_EQUAL_STRING("none", FindState(messages, "domo/dev/room/preset").c_str());
    TEST_ASSERT_EQUAL_STRING("7.0", FindState(messages, "domo/dev/room/temp").c_str());
    TEST_ASSERT_EQUAL_STRING("off", FindState(messages, "domo/dev/room/action").c_str());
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

    device.ProcessCommand("mode/set", "auto");
    TEST_ASSERT_EQUAL(ClimateMode::Auto, filter->GetMode());
}

void ClimateDevice_BuildStateMessages_Auto_ShowsTheActivePreset()
{
    // Arrange
    auto filter = std::make_shared<ClimateFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    ClimateDevice device("room", filter, eventBus);
    filter->SetPreset(ClimatePreset::Night);
    filter->SetMode(ClimateMode::Auto);

    // Act
    const auto messages = device.BuildStateMessages();

    // Assert
    TEST_ASSERT_EQUAL_STRING("auto", FindState(messages, "domo/dev/room/mode").c_str());
    TEST_ASSERT_EQUAL_STRING("night", FindState(messages, "domo/dev/room/preset").c_str());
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

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(ClimateDevice_Constructor_SetsId);
    RUN_TEST(ClimateDevice_BuildDiscoveryTopic_ReturnsValidTopic);
    RUN_TEST(ClimateDevice_BuildDiscoveryPayload_HasPresets);
    RUN_TEST(ClimateDevice_BuildStateMessages_DescribesTheThermostat);
    RUN_TEST(ClimateDevice_BuildStateMessages_Off_HasNoPreset);
    RUN_TEST(ClimateDevice_BuildStateMessages_Auto_ShowsTheActivePreset);
    RUN_TEST(ClimateDevice_ProcessCommand_ControlsTheFilter);
    RUN_TEST(ClimateDevice_StateChanges_QueuePublishState);

    return UNITY_END();
}
