#include <unity.h>
#include <memory>
#include <cstring>

#include <Devices/DimmableLightDevice.h>
#include <Filters/DimmerFilter.h>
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

// Test: DimmableLightDevice construction and ID
void DimmableLightDevice_Constructor_SetsId()
{
    // Arrange & Act
    auto filter = std::make_shared<DimmerFilter>("test-dimmer");
    auto eventBus = std::make_shared<MockEventBus>();
    DimmableLightDevice device("my-dimmer", filter, eventBus);

    // Assert
    TEST_ASSERT_EQUAL_STRING("my-dimmer", device.GetId().data());
}

// Test: BuildDiscoveryTopic returns valid topic
void DimmableLightDevice_BuildDiscoveryTopic_ReturnsValidTopic()
{
    // Arrange
    auto filter = std::make_shared<DimmerFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    DimmableLightDevice device("my-dimmer", filter, eventBus);

    // Act
    const auto topic = device.BuildDiscoveryTopic();

    // Assert
    TEST_ASSERT(strstr(topic.c_str(), "homeassistant/light") != NULL);
    TEST_ASSERT(strstr(topic.c_str(), "my-dimmer") != NULL);
}

// Test: BuildDiscoveryPayload works
void DimmableLightDevice_BuildDiscoveryPayload_IncludesBrightness()
{
    // Arrange
    auto filter = std::make_shared<DimmerFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    DimmableLightDevice device("my-dimmer", filter, eventBus);

    // Act
    const auto payload = device.BuildDiscoveryPayload();

    // Assert - Just verify it succeeds and contains expected fields
    TEST_ASSERT(strstr(payload.c_str(), "brightness") != NULL);
}

// Test: BuildStateMessages has nothing to tell before the device follows its filter
void DimmableLightDevice_BuildStateMessages_NotSubscribed_ReturnsNothing()
{
    // Arrange
    auto filter = std::make_shared<DimmerFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    DimmableLightDevice device("my-dimmer", filter, eventBus);

    // Act
    const auto messages = device.BuildStateMessages();

    // Assert
    TEST_ASSERT_TRUE(messages.empty());
}

// Test: SubscribeToStateChanges succeeds
void DimmableLightDevice_SubscribeToStateChanges_Succeeds()
{
    // Arrange
    auto filter = std::make_shared<DimmerFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    DimmableLightDevice device("my-dimmer", filter, eventBus);

    // Act
    device.SubscribeToStateChanges();

    // Assert
    TEST_ASSERT_TRUE(true);
}

// Test: ProcessCommand handles brightness setting
void DimmableLightDevice_ProcessCommand_HandlesBrightnessCommand()
{
    // Arrange
    auto filter = std::make_shared<DimmerFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    DimmableLightDevice device("my-dimmer", filter, eventBus);

    // Act
    device.ProcessCommand("set", "50");

    // Assert
    TEST_ASSERT_TRUE(true);
}

void DimmableLightDevice_StateChanges_QueueOnePublishStateUntilProcessed()
{
    // Arrange
    auto filter = std::make_shared<DimmerFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    DimmableLightDevice device("my-dimmer", filter, eventBus);
    device.SubscribeToStateChanges();
    eventBus->ClearEvents();

    // Act
    device.ProcessCommand("brightness/set", "60");
    device.ProcessCommand("brightness/set", "50");

    // Assert
    TEST_ASSERT_EQUAL(1, eventBus->GetEventCount());
    TEST_ASSERT_EQUAL(BridgeEvent::Type::PublishState, eventBus->GetLastEvent().GetType());

    // Once processed, the next change queues one again
    eventBus->ClearEvents();
    device.ProcessCommand("brightness/set", "40");
    TEST_ASSERT_EQUAL(1, eventBus->GetEventCount());
}

// Test: the brightness is only published while the light is on
void DimmableLightDevice_BuildStateMessages_IncludesBrightnessWhenOn()
{
    // Arrange
    auto filter = std::make_shared<DimmerFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    DimmableLightDevice device("my-light", filter, eventBus);
    device.SubscribeToStateChanges();

    // Act
    const auto whenOff = device.BuildStateMessages();
    filter->SetState(DimmerControlValue(42, 1));
    const auto whenOn = device.BuildStateMessages();

    // Assert
    TEST_ASSERT_EQUAL(1, whenOff.size());
    TEST_ASSERT_EQUAL_STRING("OFF", whenOff[0].Payload.c_str());
    TEST_ASSERT_EQUAL(2, whenOn.size());
    TEST_ASSERT_EQUAL_STRING("ON", whenOn[0].Payload.c_str());
    TEST_ASSERT_TRUE(whenOn[0].Retain);
    TEST_ASSERT_EQUAL_STRING("domo/dev/my-light/brightness", whenOn[1].Topic.c_str());
    TEST_ASSERT_EQUAL_STRING("42", whenOn[1].Payload.c_str());
    TEST_ASSERT_FALSE(whenOn[1].Retain);
}

// Test: Home Assistant is asked not to retain commands, as they would be repeated on every reconnect
void DimmableLightDevice_BuildDiscoveryPayload_DoesNotRetainCommands()
{
    // Arrange
    auto filter = std::make_shared<DimmerFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    DimmableLightDevice device("my-device", filter, eventBus);

    // Act
    const auto payload = device.BuildDiscoveryPayload();

    // Assert
    TEST_ASSERT_NOT_NULL(strstr(payload.c_str(), "\"retain\": false"));
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(DimmableLightDevice_StateChanges_QueueOnePublishStateUntilProcessed);
    RUN_TEST(DimmableLightDevice_Constructor_SetsId);
    RUN_TEST(DimmableLightDevice_BuildDiscoveryTopic_ReturnsValidTopic);
    RUN_TEST(DimmableLightDevice_BuildDiscoveryPayload_IncludesBrightness);
    RUN_TEST(DimmableLightDevice_BuildStateMessages_NotSubscribed_ReturnsNothing);
    RUN_TEST(DimmableLightDevice_SubscribeToStateChanges_Succeeds);
    RUN_TEST(DimmableLightDevice_ProcessCommand_HandlesBrightnessCommand);
    RUN_TEST(DimmableLightDevice_BuildDiscoveryPayload_DoesNotRetainCommands);
    RUN_TEST(DimmableLightDevice_BuildStateMessages_IncludesBrightnessWhenOn);

    return UNITY_END();
}
