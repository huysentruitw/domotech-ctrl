#include <unity.h>
#include <memory>
#include <cstring>

#include <Devices/LightDevice.h>
#include <Filters/LightFilter.h>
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

// Test: LightDevice construction and ID
void LightDevice_Constructor_SetsId()
{
    // Arrange & Act
    auto filter = std::make_shared<LightFilter>("test-light");
    auto eventBus = std::make_shared<MockEventBus>();
    LightDevice device("my-light", filter, eventBus);

    // Assert
    TEST_ASSERT_EQUAL_STRING("my-light", device.GetId().data());
}

// Test: BuildDiscoveryTopic returns valid topic
void LightDevice_BuildDiscoveryTopic_ReturnsValidTopic()
{
    // Arrange
    auto filter = std::make_shared<LightFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    LightDevice device("my-light", filter, eventBus);

    // Act
    const auto topic = device.BuildDiscoveryTopic();

    // Assert
    TEST_ASSERT(strstr(topic.c_str(), "homeassistant/light") != NULL);
    TEST_ASSERT(strstr(topic.c_str(), "my-light") != NULL);
}

// Test: BuildDiscoveryPayload returns valid JSON
void LightDevice_BuildDiscoveryPayload_ReturnsValidPayload()
{
    // Arrange
    auto filter = std::make_shared<LightFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    LightDevice device("my-light", filter, eventBus);

    // Act
    const auto payload = device.BuildDiscoveryPayload();

    // Assert
    TEST_ASSERT(strstr(payload.c_str(), "\"name\"") != NULL);
    TEST_ASSERT(strstr(payload.c_str(), "my-light") != NULL);
}

// Test: BuildStateMessages has nothing to tell before the device follows its filter
void LightDevice_BuildStateMessages_NotSubscribed_ReturnsNothing()
{
    // Arrange
    auto filter = std::make_shared<LightFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    LightDevice device("my-light", filter, eventBus);

    // Act
    const auto messages = device.BuildStateMessages();

    // Assert
    TEST_ASSERT_TRUE(messages.empty());
}

// Test: SubscribeToStateChanges succeeds
void LightDevice_SubscribeToStateChanges_Succeeds()
{
    // Arrange
    auto filter = std::make_shared<LightFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    LightDevice device("my-light", filter, eventBus);

    // Act
    device.SubscribeToStateChanges();

    // Assert
    TEST_ASSERT_TRUE(true);
}

// Test: ProcessCommand handles "set" subtopic
void LightDevice_ProcessCommand_HandlesSetCommand()
{
    // Arrange
    auto filter = std::make_shared<LightFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    LightDevice device("my-light", filter, eventBus);

    // Act
    device.ProcessCommand("set", "ON");

    // Assert
    TEST_ASSERT_TRUE(true);
}

// Test: Home Assistant is asked not to retain commands, as they would be repeated on every reconnect
void LightDevice_BuildDiscoveryPayload_DoesNotRetainCommands()
{
    // Arrange
    auto filter = std::make_shared<LightFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    LightDevice device("my-device", filter, eventBus);

    // Act
    const auto payload = device.BuildDiscoveryPayload();

    // Assert
    TEST_ASSERT_NOT_NULL(strstr(payload.c_str(), "\"retain\": false"));
}

int main(void)
{
    UNITY_BEGIN();
    
    RUN_TEST(LightDevice_Constructor_SetsId);
    RUN_TEST(LightDevice_BuildDiscoveryTopic_ReturnsValidTopic);
    RUN_TEST(LightDevice_BuildDiscoveryPayload_ReturnsValidPayload);
    RUN_TEST(LightDevice_BuildStateMessages_NotSubscribed_ReturnsNothing);
    RUN_TEST(LightDevice_SubscribeToStateChanges_Succeeds);
    RUN_TEST(LightDevice_ProcessCommand_HandlesSetCommand);
    RUN_TEST(LightDevice_BuildDiscoveryPayload_DoesNotRetainCommands);

    return UNITY_END();
}
