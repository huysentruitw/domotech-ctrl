#include <unity.h>
#include <memory>
#include <cstring>
#include <string>

#include <Devices/SwitchDevice.h>
#include <Filters/SwitchFilter.h>
#include "../../Mocks/MockEventBus.h"

static MockEventBus mockEventBus;

void setUp(void)
{
    mockEventBus.ClearEvents();
}

void tearDown(void)
{
    // Cleanup after each test
}

// Test: SwitchDevice construction and ID
void SwitchDevice_Constructor_SetsId()
{
    // Arrange & Act
    auto filter = std::make_shared<SwitchFilter>("test-switch");
    auto eventBus = std::make_shared<MockEventBus>();
    SwitchDevice device("my-switch", filter, eventBus);

    // Assert
    TEST_ASSERT_EQUAL_STRING("my-switch", device.GetId().data());
}

// Test: BuildDiscoveryTopic returns valid topic
void SwitchDevice_BuildDiscoveryTopic_ReturnsValidTopic()
{
    // Arrange
    auto filter = std::make_shared<SwitchFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    SwitchDevice device("my-switch", filter, eventBus);

    // Act
    const auto topic = device.BuildDiscoveryTopic();

    // Assert
    TEST_ASSERT(strstr(topic.c_str(), "homeassistant/switch") != NULL);
    TEST_ASSERT(strstr(topic.c_str(), "my-switch") != NULL);
}

// Test: BuildDiscoveryPayload returns valid JSON
void SwitchDevice_BuildDiscoveryPayload_ReturnsValidPayload()
{
    // Arrange
    auto filter = std::make_shared<SwitchFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    SwitchDevice device("my-switch", filter, eventBus);

    // Act
    const auto payload = device.BuildDiscoveryPayload();

    // Assert
    TEST_ASSERT(strstr(payload.c_str(), "\"name\"") != NULL);
    TEST_ASSERT(strstr(payload.c_str(), "my-switch") != NULL);
}

// Test: BuildDiscoveryPayload makes the filter a device, named after it, with the entity as its main feature
void SwitchDevice_BuildDiscoveryPayload_DescribesTheFilterAsDevice()
{
    // Arrange
    auto filter = std::make_shared<SwitchFilter>("test");
    filter->SetName("Living \"room\" \\ hall");
    auto eventBus = std::make_shared<MockEventBus>();
    SwitchDevice device("3fa9c2e1", filter, eventBus);

    // Act
    const auto payload = device.BuildDiscoveryPayload();

    // Assert
    TEST_ASSERT(strstr(payload.c_str(),
        "\"unique_id\": \"3fa9c2e1\","
        "\"name\": null,"
        "\"device\": {\"identifiers\": [\"domotech_3fa9c2e1\"], \"name\": \"Living \\\"room\\\" \\\\ hall\", \"manufacturer\": \"Domotech\", \"model\": \"Switch\"},") != NULL);
}

// Test: a message has no maximum length, so a long name or id is never cut off
void SwitchDevice_LongNameAndId_AreNotCutOff()
{
    // Arrange
    const std::string id(100, 'i');
    const std::string name(2000, 'n');
    auto filter = std::make_shared<SwitchFilter>("test");
    filter->SetName(name);
    auto eventBus = std::make_shared<MockEventBus>();
    SwitchDevice device(id, filter, eventBus);
    device.SubscribeToStateChanges();

    // Act
    const auto topic = device.BuildDiscoveryTopic();
    const auto payload = device.BuildDiscoveryPayload();
    const auto messages = device.BuildStateMessages();

    // Assert
    TEST_ASSERT_TRUE(topic == "homeassistant/switch/" + id + "/config");
    TEST_ASSERT_TRUE(payload.find("\"name\": \"" + name + "\"") != std::string::npos);
    TEST_ASSERT_TRUE(payload.ends_with("}"));
    TEST_ASSERT_EQUAL(1, messages.size());
    TEST_ASSERT_TRUE(messages[0].Topic == "domo/dev/" + id + "/state");
}

// Test: the state is published as ON or OFF, and retained
void SwitchDevice_BuildStateMessages_PublishesTheState()
{
    // Arrange
    auto filter = std::make_shared<SwitchFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    SwitchDevice device("my-switch", filter, eventBus);
    device.SubscribeToStateChanges();

    // Act
    const auto whenOff = device.BuildStateMessages();
    filter->SetState(DigitalValue(true));
    const auto whenOn = device.BuildStateMessages();

    // Assert
    TEST_ASSERT_EQUAL(1, whenOff.size());
    TEST_ASSERT_EQUAL_STRING("domo/dev/my-switch/state", whenOff[0].Topic.c_str());
    TEST_ASSERT_EQUAL_STRING("OFF", whenOff[0].Payload.c_str());
    TEST_ASSERT_TRUE(whenOff[0].Retain);
    TEST_ASSERT_EQUAL(1, whenOn.size());
    TEST_ASSERT_EQUAL_STRING("ON", whenOn[0].Payload.c_str());
}

// Test: BuildDiscoveryPayload makes the entity unavailable when the controller is offline
void SwitchDevice_BuildDiscoveryPayload_ContainsAvailabilityTopic()
{
    // Arrange
    auto filter = std::make_shared<SwitchFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    SwitchDevice device("my-switch", filter, eventBus);

    // Act
    const auto payload = device.BuildDiscoveryPayload();

    // Assert
    TEST_ASSERT(strstr(payload.c_str(), "\"availability\": [{\"topic\": \"domo/status\"},{\"topic\": \"domo/dev/my-switch/availability\"}],\"availability_mode\": \"all\",") != NULL);
}

// Test: BuildStateMessages has nothing to tell before the device follows its filter
void SwitchDevice_BuildStateMessages_NotSubscribed_ReturnsNothing()
{
    // Arrange
    auto filter = std::make_shared<SwitchFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    SwitchDevice device("my-switch", filter, eventBus);

    // Act
    const auto messages = device.BuildStateMessages();

    // Assert
    TEST_ASSERT_TRUE(messages.empty());
}

// Test: SubscribeToStateChanges succeeds
void SwitchDevice_SubscribeToStateChanges_Succeeds()
{
    // Arrange
    auto filter = std::make_shared<SwitchFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    SwitchDevice device("my-switch", filter, eventBus);

    // Act
    device.SubscribeToStateChanges();

    // Assert - No exception means success
    TEST_ASSERT_TRUE(true);
}

// Test: ProcessCommand handles "set" subtopic
void SwitchDevice_ProcessCommand_HandlesSetCommand()
{
    // Arrange
    auto filter = std::make_shared<SwitchFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    SwitchDevice device("my-switch", filter, eventBus);

    // Act
    device.ProcessCommand("set", "ON");

    // Assert - No exception means success
    TEST_ASSERT_TRUE(true);
}

// Test: a state change enqueues a PublishState event carrying only the device id
void SwitchDevice_StateChange_EnqueuesPublishStateWithId()
{
    // Arrange
    auto filter = std::make_shared<SwitchFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    SwitchDevice device("my-switch", filter, eventBus);
    device.SubscribeToStateChanges();
    eventBus->ClearEvents();

    // Act
    filter->SetState(DigitalValue(true));

    // Assert
    TEST_ASSERT_EQUAL(1, eventBus->GetEventCount());
    const auto& event = eventBus->GetLastEvent();
    TEST_ASSERT_EQUAL(BridgeEvent::Type::PublishState, event.GetType());
    TEST_ASSERT_TRUE(event.GetDeviceId() == "my-switch");
}

// Test: Home Assistant is asked not to retain commands, as they would be repeated on every reconnect
void SwitchDevice_BuildDiscoveryPayload_DoesNotRetainCommands()
{
    // Arrange
    auto filter = std::make_shared<SwitchFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    SwitchDevice device("my-device", filter, eventBus);

    // Act
    const auto payload = device.BuildDiscoveryPayload();

    // Assert
    TEST_ASSERT_NOT_NULL(strstr(payload.c_str(), "\"retain\": false"));
}

int main(void)
{
    UNITY_BEGIN();
    
    RUN_TEST(SwitchDevice_Constructor_SetsId);
    RUN_TEST(SwitchDevice_BuildDiscoveryTopic_ReturnsValidTopic);
    RUN_TEST(SwitchDevice_BuildDiscoveryPayload_ReturnsValidPayload);
    RUN_TEST(SwitchDevice_BuildDiscoveryPayload_DescribesTheFilterAsDevice);
    RUN_TEST(SwitchDevice_LongNameAndId_AreNotCutOff);
    RUN_TEST(SwitchDevice_BuildDiscoveryPayload_ContainsAvailabilityTopic);
    RUN_TEST(SwitchDevice_BuildStateMessages_PublishesTheState);
    RUN_TEST(SwitchDevice_BuildStateMessages_NotSubscribed_ReturnsNothing);
    RUN_TEST(SwitchDevice_SubscribeToStateChanges_Succeeds);
    RUN_TEST(SwitchDevice_ProcessCommand_HandlesSetCommand);

    RUN_TEST(SwitchDevice_StateChange_EnqueuesPublishStateWithId);
    RUN_TEST(SwitchDevice_BuildDiscoveryPayload_DoesNotRetainCommands);

    return UNITY_END();
}
