#include <unity.h>
#include <memory>

#include <Processor.h>
#include "../../Mocks/MockEventBus.h"
#include "../../Mocks/MockMqttClient.h"
#include "../../Mocks/MockDevice.h"
#include "../../Mocks/MockGraphAccess.h"

static MockMqttClient mockMqttClient;
static MockEventBus mockEventBus;
static MockGraphAccess mockGraph;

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
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    auto device = std::make_shared<MockDevice>("test-device-1");

    // Act
    processor.RegisterDevice(device);

    // Assert
    TEST_ASSERT_EQUAL(1, mockEventBus.GetEventCount());
    const auto& event = mockEventBus.GetLastEvent();
    TEST_ASSERT_EQUAL(BridgeEvent::Type::CompleteDeviceRegistration, event.GetType());
    TEST_ASSERT_TRUE(event.GetDeviceId() == "test-device-1");
}

// Test: UnregisterDevice enqueues UnregisterDevice event
void Processor_UnregisterDevice_EnqueuesUnregisterDeviceEvent()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus, mockGraph);

    // Act
    processor.UnregisterDevice("test-device-1");

    // Assert
    TEST_ASSERT_EQUAL(1, mockEventBus.GetEventCount());
    const auto& event = mockEventBus.GetLastEvent();
    TEST_ASSERT_EQUAL(BridgeEvent::Type::UnregisterDevice, event.GetType());
    TEST_ASSERT_TRUE(event.GetDeviceId() == "test-device-1");
}

// Test: Process MqttConnected subscribes to topic
void Processor_ProcessMqttConnected_SubscribesToTopic()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    const BridgeEvent event = BridgeEvent::MqttConnected();

    // Act
    processor.Process(event);

    // Assert
    TEST_ASSERT_EQUAL(2, mockMqttClient.GetSubscriptionCount());
    TEST_ASSERT_TRUE(mockMqttClient.HasSubscription("domo/dev/#"));
    TEST_ASSERT_TRUE(mockMqttClient.HasSubscription("homeassistant/status"));
}

// Test: Process MqttConnected announces the controller online, retained, before any discovery
void Processor_ProcessMqttConnected_PublishesOnlineRetainedBeforeDiscovery()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    processor.RegisterDevice(std::make_shared<MockDevice>("device-1"));
    mockEventBus.ClearEvents();

    // Act
    processor.Process(BridgeEvent::MqttConnected());
    processor.Process(BridgeEvent::PublishNextDiscovery());

    // Assert
    TEST_ASSERT_TRUE(mockMqttClient.GetPublicationCount() > 1);
    const auto& status = mockMqttClient.GetPublicationAt(0);
    TEST_ASSERT_EQUAL_STRING("domo/status", status.topic.c_str());
    TEST_ASSERT_EQUAL_STRING("online", status.payload.c_str());
    TEST_ASSERT_TRUE(status.retain);
    TEST_ASSERT_TRUE(mockMqttClient.HasPublicationWithTopic("homeassistant/switch/device-1/config"));
}

// Test: Home Assistant coming online gets every discovery message again
void Processor_HomeAssistantOnline_RepublishesAllDiscovery()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    processor.RegisterDevice(std::make_shared<MockDevice>("device-1"));
    processor.RegisterDevice(std::make_shared<MockDevice>("device-2"));
    processor.Process(BridgeEvent::MqttConnected());
    while (mockEventBus.HasEventWithTypeValue(static_cast<int>(BridgeEvent::Type::PublishNextDiscovery)))
    {
        mockEventBus.ClearEvents();
        processor.Process(BridgeEvent::PublishNextDiscovery());
    }
    mockMqttClient.ClearAll();
    mockEventBus.ClearEvents();

    // Act
    processor.Process(*BridgeEvent::MqttData("homeassistant/status", "online"));
    for (int i = 0; i < 2; i++)
        processor.Process(BridgeEvent::PublishNextDiscovery());

    // Assert
    TEST_ASSERT_TRUE(mockMqttClient.HasPublicationWithTopic("homeassistant/switch/device-1/config"));
    TEST_ASSERT_TRUE(mockMqttClient.HasPublicationWithTopic("homeassistant/switch/device-2/config"));
}

// Test: Home Assistant going offline needs nothing
void Processor_HomeAssistantOffline_DoesNothing()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    auto device = std::make_shared<MockDevice>("homeassistant");
    processor.RegisterDevice(device);
    mockEventBus.ClearEvents();

    // Act
    processor.Process(*BridgeEvent::MqttData("homeassistant/status", "offline"));

    // Assert
    TEST_ASSERT_EQUAL(0, mockEventBus.GetEventCount());
    TEST_ASSERT_EQUAL(0, device->GetProcessCommandCount());
}

// Test: Home Assistant coming online without devices needs nothing
void Processor_HomeAssistantOnline_WithoutDevices_DoesNothing()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus, mockGraph);

    // Act
    processor.Process(*BridgeEvent::MqttData("homeassistant/status", "online"));

    // Assert
    TEST_ASSERT_EQUAL(0, mockEventBus.GetEventCount());
}

// Test: Process MqttConnected with registered devices enqueues discovery
void Processor_ProcessMqttConnected_WithRegisteredDevices_EnqueuesDiscovery()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    auto device = std::make_shared<MockDevice>("device-1");
    processor.RegisterDevice(device);
    mockEventBus.ClearEvents();

    const BridgeEvent connectedEvent = BridgeEvent::MqttConnected();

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
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    auto device = std::make_shared<MockDevice>("device-1");
    processor.RegisterDevice(device);
    
    // Device was registered, now process the CompleteDeviceRegistration
    // that was queued from RegisterDevice
    mockEventBus.ClearEvents();
    mockMqttClient.ClearAll();

    // Process one discovery cycle through MqttConnected 
    const BridgeEvent connEvent = BridgeEvent::MqttConnected();
    processor.Process(connEvent);

    // Act - Process the discovery publish that was queued
    const BridgeEvent nextEvent = BridgeEvent::PublishNextDiscovery();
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
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    auto device = std::make_shared<MockDevice>("my-switch");
    processor.RegisterDevice(device);

    const BridgeEvent dataEvent = *BridgeEvent::MqttData("domo/dev/my-switch/set", "ON");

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
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    auto device = std::make_shared<MockDevice>("my-switch");
    processor.RegisterDevice(device);

    const BridgeEvent dataEvent = *BridgeEvent::MqttData("wrong/prefix/my-switch/set", "ON");

    // Act
    processor.Process(dataEvent);

    // Assert
    TEST_ASSERT_EQUAL(0, device->GetProcessCommandCount());
}

// Test: Process MqttData ignores messages without subtopic
void Processor_ProcessMqttData_IgnoresNoSubtopic()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    auto device = std::make_shared<MockDevice>("my-switch");
    processor.RegisterDevice(device);

    const BridgeEvent dataEvent = *BridgeEvent::MqttData("domo/dev/my-switch", "");

    // Act
    processor.Process(dataEvent);

    // Assert
    TEST_ASSERT_EQUAL(0, device->GetProcessCommandCount());
}

// Test: Process PublishState publishes to MQTT
void Processor_ProcessPublishState_PublishesToMqtt()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    processor.RegisterDevice(std::make_shared<MockDevice>("lamp"));
    mockMqttClient.ClearAll();

    const BridgeEvent stateEvent = BridgeEvent::PublishState("lamp");

    // Act
    processor.Process(stateEvent);

    // Assert
    TEST_ASSERT_EQUAL(1, mockMqttClient.GetPublicationCount());
    const auto& pub = mockMqttClient.GetPublicationAt(0);
    TEST_ASSERT_EQUAL_STRING("domo/dev/lamp/state", pub.topic.c_str());
    TEST_ASSERT_EQUAL_STRING("ON", pub.payload.c_str());
    TEST_ASSERT_TRUE(pub.retain);
}

// Test: PublishState of an unknown device publishes nothing
void Processor_ProcessPublishState_UnknownDevice_PublishesNothing()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    mockMqttClient.ClearAll();

    const BridgeEvent stateEvent = BridgeEvent::PublishState("lamp");

    // Act
    processor.Process(stateEvent);

    // Assert
    TEST_ASSERT_EQUAL(0, mockMqttClient.GetPublicationCount());
}

// Test: Process UnregisterDevice removes device and publishes removal
void Processor_ProcessUnregisterDevice_RemovesDeviceAndPublishes()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    auto device = std::make_shared<MockDevice>("old-device");
    processor.RegisterDevice(device);
    mockEventBus.ClearEvents();
    mockMqttClient.ClearAll();

    const BridgeEvent unreg = BridgeEvent::UnregisterDevice("old-device");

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
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    auto device = std::make_shared<MockDevice>("lamp-1");
    processor.RegisterDevice(device);

    const BridgeEvent connEvent = BridgeEvent::MqttConnected();
    processor.Process(connEvent);
    mockMqttClient.ClearAll();

    const BridgeEvent nextEvent = BridgeEvent::PublishNextDiscovery();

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
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    auto device1 = std::make_shared<MockDevice>("device-1");
    auto device2 = std::make_shared<MockDevice>("device-2");
    processor.RegisterDevice(device1);
    processor.RegisterDevice(device2);

    const BridgeEvent connEvent = BridgeEvent::MqttConnected();
    processor.Process(connEvent);
    mockEventBus.ClearEvents();

    const BridgeEvent nextEvent = BridgeEvent::PublishNextDiscovery();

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
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    auto device1 = std::make_shared<MockDevice>("switch-1");
    auto device2 = std::make_shared<MockDevice>("switch-2");
    processor.RegisterDevice(device1);
    processor.RegisterDevice(device2);

    mockEventBus.ClearEvents();
    mockMqttClient.ClearAll();

    // Connect to trigger discovery
    const BridgeEvent connEvent = BridgeEvent::MqttConnected();
    processor.Process(connEvent);

    // Process first discovery
    const BridgeEvent nextEvent = BridgeEvent::PublishNextDiscovery();
    processor.Process(nextEvent);

    // Process second discovery
    processor.Process(nextEvent);

    // Assert
    TEST_ASSERT_TRUE(mockMqttClient.HasPublicationWithTopic(
        "homeassistant/switch/switch-1/config"));
    TEST_ASSERT_TRUE(mockMqttClient.HasPublicationWithTopic(
        "homeassistant/switch/switch-2/config"));
}

// Test: Re-registering an id replaces the old device
void Processor_RegisterDevice_SameIdTwice_ReplacesDevice()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    auto oldDevice = std::make_shared<MockDevice>("my-switch");
    processor.RegisterDevice(oldDevice);
    auto newDevice = std::make_shared<MockDevice>("my-switch");
    processor.RegisterDevice(newDevice);
    oldDevice.reset();

    const BridgeEvent dataEvent = *BridgeEvent::MqttData("domo/dev/my-switch/set", "ON");

    // Act
    processor.Process(dataEvent);

    // Assert
    TEST_ASSERT_EQUAL(1, newDevice->GetProcessCommandCount());
}

// Test: Discovery after (re)connect visits every device exactly once
void Processor_ProcessPublishNextDiscovery_PublishesEachDeviceOnce()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    auto device1 = std::make_shared<MockDevice>("device-1");
    auto device2 = std::make_shared<MockDevice>("device-2");
    processor.RegisterDevice(device1);
    processor.RegisterDevice(device2);

    const BridgeEvent connEvent = BridgeEvent::MqttConnected();
    processor.Process(connEvent);

    const BridgeEvent nextEvent = BridgeEvent::PublishNextDiscovery();

    // Act
    mockEventBus.ClearEvents();
    processor.Process(nextEvent);
    const bool moreAfterFirst = mockEventBus.GetEventCount() == 1;
    mockEventBus.ClearEvents();
    processor.Process(nextEvent);
    const bool moreAfterSecond = mockEventBus.GetEventCount() != 0;
    mockMqttClient.ClearAll();
    processor.Process(nextEvent);

    // Assert
    TEST_ASSERT_TRUE(moreAfterFirst);
    TEST_ASSERT_FALSE(moreAfterSecond);
    TEST_ASSERT_EQUAL(0, mockMqttClient.GetPublicationCount());
}

class GraphCheckingDevice final : public MockDevice
{
public:
    GraphCheckingDevice(std::string_view id, const MockGraphAccess& graph) noexcept
        : MockDevice(id)
        , m_graph(graph)
    {
    }

    std::vector<StateMessage> BuildStateMessages() const noexcept override
    {
        AllCallsLocked &= m_graph.IsLocked();
        return MockDevice::BuildStateMessages();
    }

    std::string BuildDiscoveryPayload() const noexcept override
    {
        AllCallsLocked &= m_graph.IsLocked();
        return MockDevice::BuildDiscoveryPayload();
    }

    void SubscribeToStateChanges() noexcept override
    {
        AllCallsLocked &= m_graph.IsLocked();
        MockDevice::SubscribeToStateChanges();
    }

    void ProcessCommand(std::string_view subtopic, std::string_view command) const noexcept override
    {
        AllCallsLocked &= m_graph.IsLocked();
        MockDevice::ProcessCommand(subtopic, command);
    }

    mutable bool AllCallsLocked = true;

private:
    const MockGraphAccess& m_graph;
};

// Test: Commands run with the graph locked
void Processor_ProcessMqttData_RunsCommandWithGraphLocked()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    auto device = std::make_shared<GraphCheckingDevice>("lamp", mockGraph);
    processor.RegisterDevice(device);

    const BridgeEvent data = *BridgeEvent::MqttData("domo/dev/lamp/set", "ON");

    // Act
    processor.Process(data);

    // Assert
    TEST_ASSERT_EQUAL(1, device->GetProcessCommandCount());
    TEST_ASSERT_TRUE(device->AllCallsLocked);
}

// Test: Subscribing and reading states during registration and discovery run with the graph locked
void Processor_RegistrationAndDiscovery_TouchDeviceWithGraphLocked()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    auto device = std::make_shared<GraphCheckingDevice>("lamp", mockGraph);
    processor.RegisterDevice(device);
    const BridgeEvent registration = mockEventBus.GetLastEvent();

    const BridgeEvent connected = BridgeEvent::MqttConnected();
    const BridgeEvent nextDiscovery = BridgeEvent::PublishNextDiscovery();

    // Act
    processor.Process(registration);
    processor.Process(connected);
    processor.Process(nextDiscovery);

    // Assert
    TEST_ASSERT_EQUAL(1, device->GetSubscribeToStateChangesCount());
    TEST_ASSERT_TRUE(device->AllCallsLocked);
    TEST_ASSERT_TRUE(mockMqttClient.HasPublicationWithTopic("homeassistant/switch/lamp/config"));
    TEST_ASSERT_TRUE(mockMqttClient.HasPublicationWithTopic("domo/dev/lamp/state"));
}

// Replaces the device right before the graph is locked, like an update of its filter by another task
class ReplacingGraph final : public IGraphAccess
{
public:
    Processor* Target = nullptr;
    bool IsLocked = false;

    void RunWithGraphLocked(FunctionRef<void()> action) noexcept override
    {
        Target->RegisterDevice(std::make_shared<MockDevice>("lamp"));
        IsLocked = true;
        action();
        IsLocked = false;
    }
};

// Test: Destroying a device disconnects its pin, so that needs the lock too
void Processor_DeviceReplacedWhilePublishing_IsDestroyedWithGraphLocked()
{
    // Arrange
    ReplacingGraph graph;
    Processor processor(mockMqttClient, mockEventBus, graph);
    graph.Target = &processor;
    bool destroyed = false;
    bool destroyedLocked = false;
    processor.RegisterDevice(std::shared_ptr<IDevice>(new MockDevice("lamp"), [&](IDevice* device)
    {
        destroyed = true;
        destroyedLocked = graph.IsLocked;
        delete device;
    }));

    // Act
    processor.Process(BridgeEvent::CompleteDeviceRegistration("lamp"));

    // Assert
    TEST_ASSERT_TRUE(destroyed);
    TEST_ASSERT_TRUE(destroyedLocked);
}

// Test: PublishState builds the state messages with the graph locked
void Processor_ProcessPublishState_BuildsStatesWithGraphLocked()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    auto device = std::make_shared<GraphCheckingDevice>("lamp", mockGraph);
    processor.RegisterDevice(device);
    mockMqttClient.ClearAll();

    const BridgeEvent stateEvent = BridgeEvent::PublishState("lamp");

    // Act
    processor.Process(stateEvent);

    // Assert
    TEST_ASSERT_TRUE(device->AllCallsLocked);
    TEST_ASSERT_TRUE(mockMqttClient.HasPublicationWithTopic("domo/dev/lamp/state"));
}

// Test: Process MqttData ignores a retained command, which the broker sends again on every reconnect
void Processor_ProcessMqttData_IgnoresRetainedCommand()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    auto device = std::make_shared<MockDevice>("my-switch");
    processor.RegisterDevice(device);

    // Act
    processor.Process(*BridgeEvent::MqttData("domo/dev/my-switch/set", "ON", true));

    // Assert
    TEST_ASSERT_EQUAL(0, device->GetProcessCommandCount());
}

// Test: Home Assistant may retain its birth message, so that one still counts
void Processor_ProcessMqttData_RetainedHomeAssistantOnline_RepublishesDiscovery()
{
    // Arrange
    Processor processor(mockMqttClient, mockEventBus, mockGraph);
    processor.RegisterDevice(std::make_shared<MockDevice>("my-switch"));
    mockEventBus.ClearEvents();

    // Act
    processor.Process(*BridgeEvent::MqttData("homeassistant/status", "online", true));

    // Assert
    TEST_ASSERT_TRUE(mockEventBus.IsQueued(BridgeEvent::PublishNextDiscovery()));
}

int main(void)
{
    UNITY_BEGIN();
    
    RUN_TEST(Processor_RegisterDevice_EnqueuesCompleteDeviceRegistrationEvent);
    RUN_TEST(Processor_UnregisterDevice_EnqueuesUnregisterDeviceEvent);
    RUN_TEST(Processor_ProcessMqttConnected_SubscribesToTopic);
    RUN_TEST(Processor_ProcessMqttConnected_PublishesOnlineRetainedBeforeDiscovery);
    RUN_TEST(Processor_HomeAssistantOnline_RepublishesAllDiscovery);
    RUN_TEST(Processor_HomeAssistantOffline_DoesNothing);
    RUN_TEST(Processor_HomeAssistantOnline_WithoutDevices_DoesNothing);
    RUN_TEST(Processor_ProcessMqttConnected_WithRegisteredDevices_EnqueuesDiscovery);
    RUN_TEST(Processor_ProcessCompleteDeviceRegistration_PublishesDiscoveryAndState);
    RUN_TEST(Processor_ProcessMqttData_RoutesCommandToDevice);
    RUN_TEST(Processor_ProcessMqttData_IgnoresWrongPrefix);
    RUN_TEST(Processor_ProcessMqttData_IgnoresNoSubtopic);
    RUN_TEST(Processor_ProcessPublishState_PublishesToMqtt);
    RUN_TEST(Processor_ProcessPublishState_UnknownDevice_PublishesNothing);
    RUN_TEST(Processor_ProcessUnregisterDevice_RemovesDeviceAndPublishes);
    RUN_TEST(Processor_ProcessPublishNextDiscovery_PublishesDiscovery);
    RUN_TEST(Processor_ProcessPublishNextDiscovery_Multiple_EnqueuesMoreEvents);
    RUN_TEST(Processor_MultipleDeviceRegistrations_AllPublish);
    RUN_TEST(Processor_RegisterDevice_SameIdTwice_ReplacesDevice);
    RUN_TEST(Processor_ProcessPublishNextDiscovery_PublishesEachDeviceOnce);
    RUN_TEST(Processor_ProcessMqttData_RunsCommandWithGraphLocked);
    RUN_TEST(Processor_RegistrationAndDiscovery_TouchDeviceWithGraphLocked);
    RUN_TEST(Processor_DeviceReplacedWhilePublishing_IsDestroyedWithGraphLocked);
    RUN_TEST(Processor_ProcessPublishState_BuildsStatesWithGraphLocked);
    RUN_TEST(Processor_ProcessMqttData_IgnoresRetainedCommand);
    RUN_TEST(Processor_ProcessMqttData_RetainedHomeAssistantOnline_RepublishesDiscovery);

    return UNITY_END();
}
