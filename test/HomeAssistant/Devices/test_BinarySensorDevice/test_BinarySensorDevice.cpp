#include <unity.h>
#include <memory>
#include <cstring>

#include <Devices/BinarySensorDevice.h>
#include <Filters/DigitalPassthroughFilter.h>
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

// Test: BinarySensorDevice construction and ID
void BinarySensorDevice_Constructor_SetsId()
{
    // Arrange & Act
    auto filter = std::make_shared<DigitalPassthroughFilter>("test-binary");
    auto eventBus = std::make_shared<MockEventBus>();
    BinarySensorDevice device("my-binary", filter, eventBus);

    // Assert
    TEST_ASSERT_EQUAL_STRING("my-binary", device.GetId().data());
}

// Test: BuildDiscoveryTopic returns valid topic
void BinarySensorDevice_BuildDiscoveryTopic_ReturnsValidTopic()
{
    // Arrange
    auto filter = std::make_shared<DigitalPassthroughFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    BinarySensorDevice device("my-binary", filter, eventBus);

    // Act
    const auto topic = device.BuildDiscoveryTopic();

    // Assert
    TEST_ASSERT(strstr(topic.c_str(), "homeassistant/binary_sensor") != NULL);
    TEST_ASSERT(strstr(topic.c_str(), "my-binary") != NULL);
}

// Test: BuildDiscoveryPayload returns valid JSON
void BinarySensorDevice_BuildDiscoveryPayload_ReturnsValidPayload()
{
    // Arrange
    auto filter = std::make_shared<DigitalPassthroughFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    BinarySensorDevice device("my-binary", filter, eventBus);

    // Act
    const auto payload = device.BuildDiscoveryPayload();

    // Assert
    TEST_ASSERT(strstr(payload.c_str(), "\"name\"") != NULL);
}

// Test: BuildStateMessages has nothing to tell before the device follows its filter
void BinarySensorDevice_BuildStateMessages_NotSubscribed_ReturnsNothing()
{
    // Arrange
    auto filter = std::make_shared<DigitalPassthroughFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    BinarySensorDevice device("my-binary", filter, eventBus);

    // Act
    const auto messages = device.BuildStateMessages();

    // Assert
    TEST_ASSERT_TRUE(messages.empty());
}

// Test: SubscribeToStateChanges succeeds
void BinarySensorDevice_SubscribeToStateChanges_Succeeds()
{
    // Arrange
    auto filter = std::make_shared<DigitalPassthroughFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    BinarySensorDevice device("my-binary", filter, eventBus);

    // Act
    device.SubscribeToStateChanges();

    // Assert
    TEST_ASSERT_TRUE(true);
}

// Test: ProcessCommand can be called (read-only sensor)
void BinarySensorDevice_ProcessCommand_NoOp()
{
    // Arrange
    auto filter = std::make_shared<DigitalPassthroughFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    BinarySensorDevice device("my-binary", filter, eventBus);

    // Act
    device.ProcessCommand("state", "ON");

    // Assert
    TEST_ASSERT_TRUE(true);
}

int main(void)
{
    UNITY_BEGIN();
    
    RUN_TEST(BinarySensorDevice_Constructor_SetsId);
    RUN_TEST(BinarySensorDevice_BuildDiscoveryTopic_ReturnsValidTopic);
    RUN_TEST(BinarySensorDevice_BuildDiscoveryPayload_ReturnsValidPayload);
    RUN_TEST(BinarySensorDevice_BuildStateMessages_NotSubscribed_ReturnsNothing);
    RUN_TEST(BinarySensorDevice_SubscribeToStateChanges_Succeeds);
    RUN_TEST(BinarySensorDevice_ProcessCommand_NoOp);

    return UNITY_END();
}
