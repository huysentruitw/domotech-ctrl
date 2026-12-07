#include <unity.h>
#include <memory>

#include <Processor.h>
#include "../../Mocks/MockEventBus.h"
#include "../../Mocks/MockMqttClient.h"
#include "../../Mocks/MockDevice.h"

static MockMqttClient mockMqttClient;
static MockEventBus mockEventBus;

void setUp(void)
{
    mockMqttClient.ClearAll();
    mockEventBus.ClearEvents();
}

void tearDown(void)
{
    // Cleanup after each test
}

// Test: RegisterDevice enqueues CompleteDeviceRegistration event
void Processor_RegisterDevice_EnqueuesCompleteDeviceRegistrationEvent()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus);
    auto device = std::make_shared<MockDevice>("test-device-1");

    // Act
    processor.RegisterDevice(device);

    // Assert
    TEST_ASSERT_EQUAL(1, mockEventBus.GetEventCount());
    const auto& event = mockEventBus.GetLastEvent();
    TEST_ASSERT_EQUAL(BridgeEvent::Type::CompleteDeviceRegistration, event.Type);
    TEST_ASSERT_EQUAL(13, event.IdLength); // "test-device-1"
}

// Test: UnregisterDevice enqueues UnregisterDevice event carrying the discovery topic
void Processor_UnregisterDevice_EnqueuesUnregisterDeviceEvent()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus);
    processor.RegisterDevice(std::make_shared<MockDevice>("test-device-1"));
    mockEventBus.ClearEvents();

    // Act
    processor.UnregisterDevice("test-device-1");

    // Assert
    TEST_ASSERT_EQUAL(1, mockEventBus.GetEventCount());
    const auto& event = mockEventBus.GetLastEvent();
    TEST_ASSERT_EQUAL(BridgeEvent::Type::UnregisterDevice, event.Type);
    TEST_ASSERT_EQUAL(13, event.IdLength);
    TEST_ASSERT_EQUAL_STRING("homeassistant/switch/test-device-1/config", event.Topic);
}

// Test: UnregisterDevice of an unknown device does nothing
void Processor_UnregisterDevice_UnknownDevice_DoesNothing()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus);

    // Act
    processor.UnregisterDevice("test-device-1");

    // Assert
    TEST_ASSERT_EQUAL(0, mockEventBus.GetEventCount());
}

// Test: UnregisterDevice releases the device immediately
void Processor_UnregisterDevice_ReleasesDevice()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus);
    auto device = std::make_shared<MockDevice>("lamp");
    std::weak_ptr<MockDevice> weakDevice = device;
    processor.RegisterDevice(device);
    device.reset();

    // Act
    processor.UnregisterDevice("lamp");

    // Assert
    TEST_ASSERT_TRUE(weakDevice.expired());
}

// Test: registering a device with an existing id replaces the old device
void Processor_RegisterDevice_SameId_ReplacesDevice()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus);
    auto oldDevice = std::make_shared<MockDevice>("lamp");
    auto newDevice = std::make_shared<MockDevice>("lamp");
    processor.RegisterDevice(oldDevice);
    processor.RegisterDevice(newDevice);

    BridgeEvent data{};
    data.Type = BridgeEvent::Type::MqttData;
    std::strcpy(data.Topic, "domo/dev/lamp/switch");
    data.TopicLength = std::strlen(data.Topic);
    std::strcpy(data.Payload, "ON");
    data.PayloadLength = 2;

    // Act
    processor.Process(data);

    // Assert
    TEST_ASSERT_EQUAL(0, oldDevice->GetProcessCommandCount());
    TEST_ASSERT_EQUAL(1, newDevice->GetProcessCommandCount());
}

// Test: unregistering then registering the same id keeps the new device,
// even though the UnregisterDevice event is processed afterwards
void Processor_UnregisterThenRegister_SameId_KeepsNewDevice()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus);
    processor.RegisterDevice(std::make_shared<MockDevice>("lamp"));
    mockEventBus.ClearEvents();

    processor.UnregisterDevice("lamp");
    const BridgeEvent unregisterEvent = mockEventBus.GetLastEvent();

    auto newDevice = std::make_shared<MockDevice>("lamp");
    processor.RegisterDevice(newDevice);

    // Act
    processor.Process(unregisterEvent);

    BridgeEvent data{};
    data.Type = BridgeEvent::Type::MqttData;
    std::strcpy(data.Topic, "domo/dev/lamp/switch");
    data.TopicLength = std::strlen(data.Topic);
    std::strcpy(data.Payload, "ON");
    data.PayloadLength = 2;
    processor.Process(data);

    // Assert
    TEST_ASSERT_EQUAL(1, newDevice->GetProcessCommandCount());
}

// Test: Process MqttConnected subscribes to topic
void Processor_ProcessMqttConnected_SubscribesToTopic()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus);
    BridgeEvent event{};
    event.Type = BridgeEvent::Type::MqttConnected;

    // Act
    processor.Process(event);

    // Assert
    TEST_ASSERT_EQUAL(1, mockMqttClient.GetSubscriptionCount());
    TEST_ASSERT_TRUE(mockMqttClient.HasSubscription("domo/dev/#"));
}

// Test: Process MqttConnected with registered devices enqueues discovery
void Processor_ProcessMqttConnected_WithRegisteredDevices_EnqueuesDiscovery()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus);
    auto device = std::make_shared<MockDevice>("device-1");
    processor.RegisterDevice(device);
    mockEventBus.ClearEvents();

    BridgeEvent connectedEvent{};
    connectedEvent.Type = BridgeEvent::Type::MqttConnected;

    // Act
    processor.Process(connectedEvent);

    // Assert
    TEST_ASSERT_TRUE(mockEventBus.HasEventWithTypeValue(
        static_cast<int>(BridgeEvent::Type::PublishNextDiscovery)));
}

// Test: Process CompleteDeviceRegistration publishes discovery and subscribes
void Processor_ProcessCompleteDeviceRegistration_PublishesDiscoveryAndState()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus);
    auto device = std::make_shared<MockDevice>("device-1");
    processor.RegisterDevice(device);
    
    // Device was registered, now process the CompleteDeviceRegistration
    // that was queued from RegisterDevice
    mockEventBus.ClearEvents();
    mockMqttClient.ClearAll();

    // Process one discovery cycle through MqttConnected 
    BridgeEvent connEvent{};
    connEvent.Type = BridgeEvent::Type::MqttConnected;
    processor.Process(connEvent);

    // Act - Process the discovery publish that was queued
    BridgeEvent nextEvent{};
    nextEvent.Type = BridgeEvent::Type::PublishNextDiscovery;
    processor.Process(nextEvent);

    // Assert - Check that discovery was published
    TEST_ASSERT_TRUE(mockMqttClient.HasPublicationWithTopic(
        "homeassistant/switch/device-1/config"));
    TEST_ASSERT_TRUE(mockMqttClient.HasPublicationWithTopic(
        "domo/dev/device-1/state"));
}

// Test: Process MqttData routes command to correct device
void Processor_ProcessMqttData_RoutesCommandToDevice()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus);
    auto device = std::make_shared<MockDevice>("my-switch");
    processor.RegisterDevice(device);

    BridgeEvent dataEvent{};
    dataEvent.Type = BridgeEvent::Type::MqttData;
    std::strcpy(dataEvent.Topic, "domo/dev/my-switch/set");
    dataEvent.TopicLength = 22;
    std::strcpy(dataEvent.Payload, "ON");
    dataEvent.PayloadLength = 2;

    // Act
    processor.Process(dataEvent);

    // Assert
    TEST_ASSERT_EQUAL(1, device->GetProcessCommandCount());
    TEST_ASSERT_EQUAL_STRING("set", device->GetLastSubtopic().c_str());
    TEST_ASSERT_EQUAL_STRING("ON", device->GetLastCommand().c_str());
}

// Test: Process MqttData ignores messages for wrong prefix
void Processor_ProcessMqttData_IgnoresWrongPrefix()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus);
    auto device = std::make_shared<MockDevice>("my-switch");
    processor.RegisterDevice(device);

    BridgeEvent dataEvent{};
    dataEvent.Type = BridgeEvent::Type::MqttData;
    std::strcpy(dataEvent.Topic, "wrong/prefix/my-switch/set");
    dataEvent.TopicLength = 26;
    std::strcpy(dataEvent.Payload, "ON");
    dataEvent.PayloadLength = 2;

    // Act
    processor.Process(dataEvent);

    // Assert
    TEST_ASSERT_EQUAL(0, device->GetProcessCommandCount());
}

// Test: Process MqttData ignores messages without subtopic
void Processor_ProcessMqttData_IgnoresNoSubtopic()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus);
    auto device = std::make_shared<MockDevice>("my-switch");
    processor.RegisterDevice(device);

    BridgeEvent dataEvent{};
    dataEvent.Type = BridgeEvent::Type::MqttData;
    std::strcpy(dataEvent.Topic, "domo/dev/my-switch");
    dataEvent.TopicLength = 18;

    // Act
    processor.Process(dataEvent);

    // Assert
    TEST_ASSERT_EQUAL(0, device->GetProcessCommandCount());
}

// Test: Process PublishState publishes to MQTT
void Processor_ProcessPublishState_PublishesToMqtt()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus);
    mockMqttClient.ClearAll();

    BridgeEvent stateEvent{};
    stateEvent.Type = BridgeEvent::Type::PublishState;
    std::strcpy(stateEvent.Topic, "domo/dev/lamp/state");
    stateEvent.TopicLength = 19;
    std::strcpy(stateEvent.Payload, "OFF");
    stateEvent.PayloadLength = 3;
    stateEvent.Retain = true;

    // Act
    processor.Process(stateEvent);

    // Assert
    TEST_ASSERT_EQUAL(1, mockMqttClient.GetPublicationCount());
    const auto& pub = mockMqttClient.GetPublicationAt(0);
    TEST_ASSERT_EQUAL_STRING("domo/dev/lamp/state", pub.topic.c_str());
    TEST_ASSERT_EQUAL_STRING("OFF", pub.payload.c_str());
    TEST_ASSERT_TRUE(pub.retain);
}

// Test: Process UnregisterDevice removes device and publishes removal
void Processor_ProcessUnregisterDevice_RemovesDeviceAndPublishes()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus);
    auto device = std::make_shared<MockDevice>("old-device");
    processor.RegisterDevice(device);
    mockEventBus.ClearEvents();
    mockMqttClient.ClearAll();

    processor.UnregisterDevice("old-device");
    const BridgeEvent unreg = mockEventBus.GetLastEvent();

    // Act
    processor.Process(unreg);

    // Assert
    // Should have published device removal (empty payload, retain=true)
    TEST_ASSERT_TRUE(mockMqttClient.GetPublicationCount() >= 1);
    const auto* removal = mockMqttClient.FindPublicationByTopic(
        "homeassistant/switch/old-device/config");
    TEST_ASSERT_NOT_NULL(removal);
    TEST_ASSERT_EQUAL_STRING("", removal->payload.c_str());
    TEST_ASSERT_TRUE(removal->retain);
}

// Test: Process PublishNextDiscovery publishes discovery for first device
void Processor_ProcessPublishNextDiscovery_PublishesDiscovery()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus);
    auto device = std::make_shared<MockDevice>("lamp-1");
    processor.RegisterDevice(device);

    BridgeEvent connEvent{};
    connEvent.Type = BridgeEvent::Type::MqttConnected;
    processor.Process(connEvent);
    mockMqttClient.ClearAll();

    BridgeEvent nextEvent{};
    nextEvent.Type = BridgeEvent::Type::PublishNextDiscovery;

    // Act
    processor.Process(nextEvent);

    // Assert
    TEST_ASSERT_TRUE(mockMqttClient.HasPublicationWithTopic(
        "homeassistant/switch/lamp-1/config"));
}

// Test: Process PublishNextDiscovery with multiple devices enqueues more events
void Processor_ProcessPublishNextDiscovery_Multiple_EnqueuesMoreEvents()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus);
    auto device1 = std::make_shared<MockDevice>("device-1");
    auto device2 = std::make_shared<MockDevice>("device-2");
    processor.RegisterDevice(device1);
    processor.RegisterDevice(device2);

    BridgeEvent connEvent{};
    connEvent.Type = BridgeEvent::Type::MqttConnected;
    processor.Process(connEvent);
    mockEventBus.ClearEvents();

    BridgeEvent nextEvent{};
    nextEvent.Type = BridgeEvent::Type::PublishNextDiscovery;

    // Act
    processor.Process(nextEvent);

    // Assert
    // Should enqueue another PublishNextDiscovery for the second device
    TEST_ASSERT_TRUE(mockEventBus.HasEventWithTypeValue(
        static_cast<int>(BridgeEvent::Type::PublishNextDiscovery)));
}

// Test: Multiple device registrations
void Processor_MultipleDeviceRegistrations_AllPublish()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus);
    auto device1 = std::make_shared<MockDevice>("switch-1");
    auto device2 = std::make_shared<MockDevice>("switch-2");
    processor.RegisterDevice(device1);
    processor.RegisterDevice(device2);

    mockEventBus.ClearEvents();
    mockMqttClient.ClearAll();

    // Connect to trigger discovery
    BridgeEvent connEvent{};
    connEvent.Type = BridgeEvent::Type::MqttConnected;
    processor.Process(connEvent);

    // Process first discovery
    BridgeEvent nextEvent{};
    nextEvent.Type = BridgeEvent::Type::PublishNextDiscovery;
    processor.Process(nextEvent);

    // Process second discovery
    processor.Process(nextEvent);

    // Assert
    TEST_ASSERT_TRUE(mockMqttClient.HasPublicationWithTopic(
        "homeassistant/switch/switch-1/config"));
    TEST_ASSERT_TRUE(mockMqttClient.HasPublicationWithTopic(
        "homeassistant/switch/switch-2/config"));
}

// Test: A device re-registered on the same discovery topic is updated in place, not deleted and re-created
void Processor_UnregisterThenRegister_SameTopic_DoesNotClearDiscovery()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus);
    processor.RegisterDevice(std::make_shared<MockDevice>("lamp"));
    mockEventBus.ClearEvents();

    processor.UnregisterDevice("lamp");
    processor.RegisterDevice(std::make_shared<MockDevice>("lamp"));
    const BridgeEvent unregisterEvent = mockEventBus.GetEventAt(0);
    const BridgeEvent registerEvent = mockEventBus.GetEventAt(1);
    mockMqttClient.ClearAll();

    // Act: events are handled in queue order
    processor.Process(unregisterEvent);
    processor.Process(registerEvent);

    // Assert: only the new discovery config (and state) is published, never an empty config
    TEST_ASSERT_TRUE(mockMqttClient.GetPublicationCount() > 0);
    for (size_t i = 0; i < mockMqttClient.GetPublicationCount(); i++)
        TEST_ASSERT_FALSE(mockMqttClient.GetPublicationAt(i).payload.empty());

    const auto* discovery = mockMqttClient.FindPublicationByTopic("homeassistant/switch/lamp/config");
    TEST_ASSERT_NOT_NULL(discovery);
}

// Test: A device re-registered as another HA component gets its old discovery topic cleared first
void Processor_UnregisterThenRegister_OtherTopic_ClearsOldDiscoveryFirst()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus);
    processor.RegisterDevice(std::make_shared<MockDevice>("lamp", "switch"));
    mockEventBus.ClearEvents();

    processor.UnregisterDevice("lamp");
    processor.RegisterDevice(std::make_shared<MockDevice>("lamp", "light"));
    const BridgeEvent unregisterEvent = mockEventBus.GetEventAt(0);
    const BridgeEvent registerEvent = mockEventBus.GetEventAt(1);
    mockMqttClient.ClearAll();

    // Act
    processor.Process(unregisterEvent);
    processor.Process(registerEvent);

    // Assert: old topic cleared (retained empty payload), then the new topic announced
    TEST_ASSERT_TRUE(mockMqttClient.GetPublicationCount() >= 2);
    const auto& clear = mockMqttClient.GetPublicationAt(0);
    TEST_ASSERT_EQUAL_STRING("homeassistant/switch/lamp/config", clear.topic.c_str());
    TEST_ASSERT_TRUE(clear.payload.empty());
    TEST_ASSERT_TRUE(clear.retain);

    const auto& announce = mockMqttClient.GetPublicationAt(1);
    TEST_ASSERT_EQUAL_STRING("homeassistant/light/lamp/config", announce.topic.c_str());
    TEST_ASSERT_FALSE(announce.payload.empty());
}

// Test: Other registered devices don't keep an unregistered device's discovery config alive
void Processor_Unregister_OtherDevicesRegistered_ClearsDiscovery()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus);
    processor.RegisterDevice(std::make_shared<MockDevice>("lamp-1"));
    processor.RegisterDevice(std::make_shared<MockDevice>("lamp-10"));
    processor.RegisterDevice(std::make_shared<MockDevice>("lamp"));
    mockEventBus.ClearEvents();

    processor.UnregisterDevice("lamp-1");
    const BridgeEvent unregisterEvent = mockEventBus.GetEventAt(0);
    mockMqttClient.ClearAll();

    // Act
    processor.Process(unregisterEvent);

    // Assert
    TEST_ASSERT_EQUAL(1, mockMqttClient.GetPublicationCount());
    const auto& clear = mockMqttClient.GetPublicationAt(0);
    TEST_ASSERT_EQUAL_STRING("homeassistant/switch/lamp-1/config", clear.topic.c_str());
    TEST_ASSERT_TRUE(clear.payload.empty());
}

int main(void)
{
    UNITY_BEGIN();
    
    RUN_TEST(Processor_RegisterDevice_EnqueuesCompleteDeviceRegistrationEvent);
    RUN_TEST(Processor_UnregisterDevice_EnqueuesUnregisterDeviceEvent);
    RUN_TEST(Processor_UnregisterDevice_UnknownDevice_DoesNothing);
    RUN_TEST(Processor_UnregisterDevice_ReleasesDevice);
    RUN_TEST(Processor_RegisterDevice_SameId_ReplacesDevice);
    RUN_TEST(Processor_UnregisterThenRegister_SameId_KeepsNewDevice);
    RUN_TEST(Processor_ProcessMqttConnected_SubscribesToTopic);
    RUN_TEST(Processor_ProcessMqttConnected_WithRegisteredDevices_EnqueuesDiscovery);
    RUN_TEST(Processor_ProcessCompleteDeviceRegistration_PublishesDiscoveryAndState);
    RUN_TEST(Processor_ProcessMqttData_RoutesCommandToDevice);
    RUN_TEST(Processor_ProcessMqttData_IgnoresWrongPrefix);
    RUN_TEST(Processor_ProcessMqttData_IgnoresNoSubtopic);
    RUN_TEST(Processor_ProcessPublishState_PublishesToMqtt);
    RUN_TEST(Processor_ProcessUnregisterDevice_RemovesDeviceAndPublishes);
    RUN_TEST(Processor_ProcessPublishNextDiscovery_PublishesDiscovery);
    RUN_TEST(Processor_ProcessPublishNextDiscovery_Multiple_EnqueuesMoreEvents);
    RUN_TEST(Processor_MultipleDeviceRegistrations_AllPublish);

    RUN_TEST(Processor_UnregisterThenRegister_SameTopic_DoesNotClearDiscovery);
    RUN_TEST(Processor_UnregisterThenRegister_OtherTopic_ClearsOldDiscoveryFirst);
    
    RUN_TEST(Processor_Unregister_OtherDevicesRegistered_ClearsDiscovery);
    
    return UNITY_END();
}
