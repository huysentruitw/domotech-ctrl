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
    char buffer[64];

    // Act
    bool result = device.BuildDiscoveryTopic(buffer, sizeof(buffer));

    // Assert
    TEST_ASSERT_TRUE(result);
    TEST_ASSERT_EQUAL_STRING("homeassistant/sensor/my-temperature/config", buffer);
}

void TemperatureSensorDevice_BuildDiscoveryPayload_DescribesATemperatureMeasurement()
{
    // Arrange
    auto filter = std::make_shared<TemperatureSensorFilter>("test");
    filter->SetName("Living room");
    auto eventBus = std::make_shared<MockEventBus>();
    TemperatureSensorDevice device("living_room_ground_floor_south", filter, eventBus);
    char buffer[1024];

    // Act
    bool result = device.BuildDiscoveryPayload(buffer, sizeof(buffer));

    // Assert
    TEST_ASSERT_TRUE(result);
    TEST_ASSERT_NOT_NULL(strstr(buffer, "\"unique_id\": \"living_room_ground_floor_south\""));
    TEST_ASSERT_NOT_NULL(strstr(buffer, "\"name\": null"));
    TEST_ASSERT_NOT_NULL(strstr(buffer, "\"device\": {\"identifiers\": [\"domotech_living_room_ground_floor_south\"], \"name\": \"Living room\""));
    TEST_ASSERT_NOT_NULL(strstr(buffer, "\"availability\": [{\"topic\": \"domo/status\"},{\"topic\": \"domo/dev/living_room_ground_floor_south/availability\"}],\"availability_mode\": \"all\""));
    TEST_ASSERT_NOT_NULL(strstr(buffer, "\"state_topic\": \"domo/dev/living_room_ground_floor_south/state\""));
    TEST_ASSERT_NOT_NULL(strstr(buffer, "\"device_class\": \"temperature\""));
    TEST_ASSERT_NOT_NULL(strstr(buffer, "\"unit_of_measurement\": \"°C\""));
    TEST_ASSERT_NOT_NULL(strstr(buffer, "\"state_class\": \"measurement\""));
}

void TemperatureSensorDevice_BuildDiscoveryPayload_TooSmallBuffer_Fails()
{
    // Arrange
    auto filter = std::make_shared<TemperatureSensorFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    TemperatureSensorDevice device("my-temperature", filter, eventBus);
    char buffer[128];

    // Act & Assert
    TEST_ASSERT_FALSE(device.BuildDiscoveryPayload(buffer, sizeof(buffer)));
}

void TemperatureSensorDevice_BuildStateMessages_NoReading_PublishesNone()
{
    // Arrange
    auto filter = std::make_shared<TemperatureSensorFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    TemperatureSensorDevice device("room", filter, eventBus);
    StateMessageList list;

    // Act
    bool result = device.BuildStateMessages(list);

    // Assert
    TEST_ASSERT_TRUE(result);
    TEST_ASSERT_EQUAL(1, list.Count());
    TEST_ASSERT_EQUAL_STRING("None", list[0].Payload);
}

void TemperatureSensorDevice_BuildStateMessages_ModuleNotReadYet_PublishesNone()
{
    // Arrange
    auto filter = std::make_shared<TemperatureSensorFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    TemperatureSensorDevice device("room", filter, eventBus);
    auto sensor = PinFactory::CreateOutputPin<TemperatureValue>();
    Pin::Connect(filter->GetPin(PinDirection::Input, 0), sensor);
    StateMessageList list;

    // Act
    bool result = device.BuildStateMessages(list);

    // Assert
    TEST_ASSERT_TRUE(result);
    TEST_ASSERT_EQUAL(1, list.Count());
    TEST_ASSERT_EQUAL_STRING("None", list[0].Payload);
}

void TemperatureSensorDevice_BuildStateMessages_PublishesTheTemperature()
{
    // Arrange
    auto filter = std::make_shared<TemperatureSensorFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    TemperatureSensorDevice device("room", filter, eventBus);
    auto sensor = PinFactory::CreateOutputPin<TemperatureValue>(TemperatureValue(19.5f));
    Pin::Connect(filter->GetPin(PinDirection::Input, 0), sensor);
    StateMessageList list;

    // Act
    bool result = device.BuildStateMessages(list);

    // Assert
    TEST_ASSERT_TRUE(result);
    TEST_ASSERT_EQUAL(1, list.Count());
    TEST_ASSERT_EQUAL_STRING("domo/dev/room/state", list[0].Topic);
    TEST_ASSERT_EQUAL_STRING("19.5", list[0].Payload);
    TEST_ASSERT_TRUE(list[0].Retain);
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

void TemperatureSensorDevice_IsAvailable_FollowsTheModuleItReads()
{
    // Arrange
    auto filter = std::make_shared<TemperatureSensorFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    TemperatureSensorDevice device("room", filter, eventBus);
    auto sensor = PinFactory::CreateOutputPin<TemperatureValue>();
    Pin::Connect(filter->GetTemperatureInputPin(), sensor);
    TEST_ASSERT_TRUE(device.IsAvailable());

    // Act
    sensor->SetReachable(false);

    // Assert
    TEST_ASSERT_FALSE(device.IsAvailable());
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(TemperatureSensorDevice_Constructor_SetsId);
    RUN_TEST(TemperatureSensorDevice_BuildDiscoveryTopic_ReturnsValidTopic);
    RUN_TEST(TemperatureSensorDevice_BuildDiscoveryPayload_DescribesATemperatureMeasurement);
    RUN_TEST(TemperatureSensorDevice_BuildDiscoveryPayload_TooSmallBuffer_Fails);
    RUN_TEST(TemperatureSensorDevice_BuildStateMessages_NoReading_PublishesNone);
    RUN_TEST(TemperatureSensorDevice_BuildStateMessages_ModuleNotReadYet_PublishesNone);
    RUN_TEST(TemperatureSensorDevice_BuildStateMessages_PublishesTheTemperature);
    RUN_TEST(TemperatureSensorDevice_TemperatureChanges_QueuePublishState);
    RUN_TEST(TemperatureSensorDevice_ProcessCommand_IsIgnored);
    RUN_TEST(TemperatureSensorDevice_IsAvailable_FollowsTheModuleItReads);

    return UNITY_END();
}
