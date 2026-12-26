#include <unity.h>
#include <cstring>
#include <memory>

#include <Devices/TemperatureSensorDevice.h>
#include <Filters/TemperatureSensorFilter.h>
#include <PinFactory.h>
#include "../../Mocks/MockEventBus.h"

void setUp(void)
{
}

void tearDown(void)
{
}

void TemperatureSensorDevice_Constructor_SetsId()
{
    // Arrange & Act
    auto filter = std::make_shared<TemperatureSensorFilter>("test-temperature");
    auto eventBus = std::make_shared<MockEventBus>();
    TemperatureSensorDevice device("my-temperature", filter, eventBus);

    // Assert
    TEST_ASSERT_EQUAL_STRING("my-temperature", device.GetId().data());
}

void TemperatureSensorDevice_BuildDiscoveryTopic_ReturnsValidTopic()
{
    // Arrange
    auto filter = std::make_shared<TemperatureSensorFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    TemperatureSensorDevice device("my-temperature", filter, eventBus);

    // Act
    const auto topic = device.BuildDiscoveryTopic();

    // Assert
    TEST_ASSERT_EQUAL_STRING("homeassistant/sensor/my-temperature/config", topic.c_str());
}

void TemperatureSensorDevice_BuildDiscoveryPayload_DescribesATemperatureMeasurement()
{
    // Arrange
    auto filter = std::make_shared<TemperatureSensorFilter>("test");
    filter->SetName("Living room");
    auto eventBus = std::make_shared<MockEventBus>();
    TemperatureSensorDevice device("living_room_ground_floor_south", filter, eventBus);

    // Act
    const auto payload = device.BuildDiscoveryPayload();

    // Assert
    TEST_ASSERT_NOT_NULL(strstr(payload.c_str(), "\"unique_id\": \"living_room_ground_floor_south\""));
    TEST_ASSERT_NOT_NULL(strstr(payload.c_str(), "\"name\": null"));
    TEST_ASSERT_NOT_NULL(strstr(payload.c_str(), "\"device\": {\"identifiers\": [\"domotech_living_room_ground_floor_south\"], \"name\": \"Living room\""));
    TEST_ASSERT_NOT_NULL(strstr(payload.c_str(), "\"availability\": [{\"topic\": \"domo/status\"},{\"topic\": \"domo/dev/living_room_ground_floor_south/availability\"}],\"availability_mode\": \"all\""));
    TEST_ASSERT_NOT_NULL(strstr(payload.c_str(), "\"state_topic\": \"domo/dev/living_room_ground_floor_south/state\""));
    TEST_ASSERT_NOT_NULL(strstr(payload.c_str(), "\"device_class\": \"temperature\""));
    TEST_ASSERT_NOT_NULL(strstr(payload.c_str(), "\"unit_of_measurement\": \"°C\""));
    TEST_ASSERT_NOT_NULL(strstr(payload.c_str(), "\"state_class\": \"measurement\""));
}

void TemperatureSensorDevice_BuildStateMessages_NoReading_PublishesNone()
{
    // Arrange
    auto filter = std::make_shared<TemperatureSensorFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    TemperatureSensorDevice device("room", filter, eventBus);

    // Act
    const auto messages = device.BuildStateMessages();

    // Assert
    TEST_ASSERT_EQUAL(1, messages.size());
    TEST_ASSERT_EQUAL_STRING("None", messages[0].Payload.c_str());
}

void TemperatureSensorDevice_BuildStateMessages_ModuleNotReadYet_PublishesNone()
{
    // Arrange
    auto filter = std::make_shared<TemperatureSensorFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    TemperatureSensorDevice device("room", filter, eventBus);
    auto sensor = PinFactory::CreateOutputPin<TemperatureValue>();
    Pin::Connect(filter->GetPin(PinDirection::Input, 0), sensor);

    // Act
    const auto messages = device.BuildStateMessages();

    // Assert
    TEST_ASSERT_EQUAL(1, messages.size());
    TEST_ASSERT_EQUAL_STRING("None", messages[0].Payload.c_str());
}

void TemperatureSensorDevice_BuildStateMessages_PublishesTheTemperature()
{
    // Arrange
    auto filter = std::make_shared<TemperatureSensorFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    TemperatureSensorDevice device("room", filter, eventBus);
    auto sensor = PinFactory::CreateOutputPin<TemperatureValue>(TemperatureValue(19.5f));
    Pin::Connect(filter->GetPin(PinDirection::Input, 0), sensor);

    // Act
    const auto messages = device.BuildStateMessages();

    // Assert
    TEST_ASSERT_EQUAL(1, messages.size());
    TEST_ASSERT_EQUAL_STRING("domo/dev/room/state", messages[0].Topic.c_str());
    TEST_ASSERT_EQUAL_STRING("19.5", messages[0].Payload.c_str());
    TEST_ASSERT_TRUE(messages[0].Retain);
}

void TemperatureSensorDevice_TemperatureChanges_QueuePublishState()
{
    // Arrange
    auto filter = std::make_shared<TemperatureSensorFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    TemperatureSensorDevice device("room", filter, eventBus);
    auto sensor = PinFactory::CreateOutputPin<TemperatureValue>(TemperatureValue(19.5f));
    Pin::Connect(filter->GetPin(PinDirection::Input, 0), sensor);
    device.SubscribeToStateChanges();
    eventBus->ClearEvents();

    // Act
    sensor->SetState(TemperatureValue(20.0f));

    // Assert
    TEST_ASSERT_EQUAL(1, eventBus->GetEventCount());
    TEST_ASSERT_EQUAL(BridgeEvent::Type::PublishState, eventBus->GetLastEvent().GetType());
}

void TemperatureSensorDevice_ProcessCommand_IsIgnored()
{
    // Arrange
    auto filter = std::make_shared<TemperatureSensorFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    TemperatureSensorDevice device("room", filter, eventBus);

    // Act
    device.ProcessCommand("state", "25");

    // Assert
    TEST_ASSERT_FALSE(filter->GetTemperature().has_value());
    TEST_ASSERT_EQUAL(0, eventBus->GetEventCount());
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(TemperatureSensorDevice_Constructor_SetsId);
    RUN_TEST(TemperatureSensorDevice_BuildDiscoveryTopic_ReturnsValidTopic);
    RUN_TEST(TemperatureSensorDevice_BuildDiscoveryPayload_DescribesATemperatureMeasurement);
    RUN_TEST(TemperatureSensorDevice_BuildStateMessages_NoReading_PublishesNone);
    RUN_TEST(TemperatureSensorDevice_BuildStateMessages_ModuleNotReadYet_PublishesNone);
    RUN_TEST(TemperatureSensorDevice_BuildStateMessages_PublishesTheTemperature);
    RUN_TEST(TemperatureSensorDevice_TemperatureChanges_QueuePublishState);
    RUN_TEST(TemperatureSensorDevice_ProcessCommand_IsIgnored);

    return UNITY_END();
}
