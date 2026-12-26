#include <unity.h>
#include <memory>
#include <cstring>

#include <Devices/CoverDevice.h>
#include <Filters/ShutterFilter.h>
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

// Test: CoverDevice construction and ID
void CoverDevice_Constructor_SetsId()
{
    // Arrange & Act
    auto filter = std::make_shared<ShutterFilter>("test-shutter");
    auto eventBus = std::make_shared<MockEventBus>();
    CoverDevice device("my-shutter", filter, eventBus);

    // Assert
    TEST_ASSERT_EQUAL_STRING("my-shutter", device.GetId().data());
}

// Test: BuildDiscoveryTopic returns valid topic
void CoverDevice_BuildDiscoveryTopic_ReturnsValidTopic()
{
    // Arrange
    auto filter = std::make_shared<ShutterFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    CoverDevice device("my-shutter", filter, eventBus);

    // Act
    const auto topic = device.BuildDiscoveryTopic();

    // Assert
    TEST_ASSERT(strstr(topic.c_str(), "homeassistant/cover") != NULL);
    TEST_ASSERT(strstr(topic.c_str(), "my-shutter") != NULL);
}

// Test: BuildDiscoveryPayload returns valid JSON
void CoverDevice_BuildDiscoveryPayload_ReturnsValidPayload()
{
    // Arrange
    auto filter = std::make_shared<ShutterFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    CoverDevice device("my-shutter", filter, eventBus);

    // Act
    const auto payload = device.BuildDiscoveryPayload();

    // Assert
    TEST_ASSERT(strstr(payload.c_str(), "\"name\"") != NULL);
}

// Test: BuildStateMessages has nothing to tell before the device follows its filter
void CoverDevice_BuildStateMessages_NotSubscribed_ReturnsNothing()
{
    // Arrange
    auto filter = std::make_shared<ShutterFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    CoverDevice device("my-shutter", filter, eventBus);

    // Act
    const auto messages = device.BuildStateMessages();

    // Assert
    TEST_ASSERT_TRUE(messages.empty());
}

// Test: SubscribeToStateChanges succeeds
void CoverDevice_SubscribeToStateChanges_Succeeds()
{
    // Arrange
    auto filter = std::make_shared<ShutterFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    CoverDevice device("my-shutter", filter, eventBus);

    // Act
    device.SubscribeToStateChanges();

    // Assert
    TEST_ASSERT_TRUE(true);
}

// Test: ProcessCommand handles shutter commands
void CoverDevice_ProcessCommand_HandlesShutterCommands()
{
    // Arrange
    auto filter = std::make_shared<ShutterFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    CoverDevice device("my-shutter", filter, eventBus);

    // Act
    device.ProcessCommand("open", "");
    device.ProcessCommand("close", "");
    device.ProcessCommand("stop", "");

    // Assert
    TEST_ASSERT_TRUE(true);
}

// Test: Home Assistant is asked not to retain commands, as they would be repeated on every reconnect
void CoverDevice_BuildDiscoveryPayload_DoesNotRetainCommands()
{
    // Arrange
    auto filter = std::make_shared<ShutterFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    CoverDevice device("my-device", filter, eventBus);

    // Act
    const auto payload = device.BuildDiscoveryPayload();

    // Assert
    TEST_ASSERT_NOT_NULL(strstr(payload.c_str(), "\"retain\": false"));
}

static void Wait(ShutterFilter& filter, int ticks)
{
    for (auto i = 0; i < ticks; i++)
        static_cast<Filter&>(filter).Every100Ms();
}

// Test: without the open and close times, there is no position to set
void CoverDevice_WithoutTimes_HasNoPosition()
{
    // Arrange
    auto filter = std::make_shared<ShutterFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    CoverDevice device("my-device", filter, eventBus);
    device.SubscribeToStateChanges();

    // Act
    const auto payload = device.BuildDiscoveryPayload();
    const auto messages = device.BuildStateMessages();

    // Assert
    TEST_ASSERT_NULL(strstr(payload.c_str(), "position"));
    TEST_ASSERT_NOT_NULL(strstr(payload.c_str(), "\"optimistic\": true"));
    TEST_ASSERT_EQUAL(1, messages.size());
    TEST_ASSERT_EQUAL_STRING("domo/dev/my-device/state", messages[0].Topic.c_str());
}

// Test: with both times, the discovery has the position topics
void CoverDevice_WithTimes_DiscoveryHasPosition()
{
    // Arrange
    auto filter = std::make_shared<ShutterFilter>("test");
    filter->SetName("A shutter with quite a long name, on the first floor");
    TEST_ASSERT_TRUE(filter->TryApplySettings("OpenTime:20,CloseTime:10"));
    auto eventBus = std::make_shared<MockEventBus>();
    CoverDevice device("0b8f6f9e-3d0c-4a53-9d7e-2f1f0a4c5b6d", filter, eventBus);

    // Act
    const auto payload = device.BuildDiscoveryPayload();

    // Assert
    TEST_ASSERT_NOT_NULL(strstr(payload.c_str(), "\"position_topic\": \"domo/dev/0b8f6f9e-3d0c-4a53-9d7e-2f1f0a4c5b6d/position\","));
    TEST_ASSERT_NOT_NULL(strstr(payload.c_str(), "\"set_position_topic\": \"domo/dev/0b8f6f9e-3d0c-4a53-9d7e-2f1f0a4c5b6d/position/set\","));
    TEST_ASSERT_NOT_NULL(strstr(payload.c_str(), "\"optimistic\": false"));
}

// Test: the position comes before the state, as Home Assistant looks at it when the state becomes STOPPED
void CoverDevice_BuildStateMessages_PublishesThePositionFirst()
{
    // Arrange
    auto filter = std::make_shared<ShutterFilter>("test");
    TEST_ASSERT_TRUE(filter->TryApplySettings("OpenTime:20,CloseTime:10"));
    auto eventBus = std::make_shared<MockEventBus>();
    CoverDevice device("my-device", filter, eventBus);
    device.SubscribeToStateChanges();
    filter->Close();
    Wait(*filter, 200);

    // Act
    const auto messages = device.BuildStateMessages();

    // Assert
    TEST_ASSERT_EQUAL(2, messages.size());
    TEST_ASSERT_EQUAL_STRING("domo/dev/my-device/position", messages[0].Topic.c_str());
    TEST_ASSERT_EQUAL_STRING("0", messages[0].Payload.c_str());
    TEST_ASSERT_EQUAL_STRING("domo/dev/my-device/state", messages[1].Topic.c_str());
    TEST_ASSERT_EQUAL_STRING("STOPPED", messages[1].Payload.c_str());
}

// Test: a position command moves the shutter, anything else is ignored
void CoverDevice_ProcessCommand_SetsThePosition()
{
    // Arrange
    auto filter = std::make_shared<ShutterFilter>("test");
    TEST_ASSERT_TRUE(filter->TryApplySettings("OpenTime:20,CloseTime:10"));
    auto eventBus = std::make_shared<MockEventBus>();
    CoverDevice device("my-device", filter, eventBus);
    filter->Close();
    Wait(*filter, 200);

    // Act & Assert
    for (const char* invalid : { "", "abc", "50%", "101", "-1", "300" })
    {
        device.ProcessCommand("position/set", invalid);
        Wait(*filter, 200);
        TEST_ASSERT_EQUAL(0, filter->GetPosition().value());
    }

    device.ProcessCommand("position/set", "40");
    Wait(*filter, 300);
    TEST_ASSERT_EQUAL(40, filter->GetPosition().value());
}

int main(void)
{
    UNITY_BEGIN();
    
    RUN_TEST(CoverDevice_Constructor_SetsId);
    RUN_TEST(CoverDevice_BuildDiscoveryTopic_ReturnsValidTopic);
    RUN_TEST(CoverDevice_BuildDiscoveryPayload_ReturnsValidPayload);
    RUN_TEST(CoverDevice_BuildStateMessages_NotSubscribed_ReturnsNothing);
    RUN_TEST(CoverDevice_SubscribeToStateChanges_Succeeds);
    RUN_TEST(CoverDevice_ProcessCommand_HandlesShutterCommands);
    RUN_TEST(CoverDevice_BuildDiscoveryPayload_DoesNotRetainCommands);
    RUN_TEST(CoverDevice_WithoutTimes_HasNoPosition);
    RUN_TEST(CoverDevice_WithTimes_DiscoveryHasPosition);
    RUN_TEST(CoverDevice_BuildStateMessages_PublishesThePositionFirst);
    RUN_TEST(CoverDevice_ProcessCommand_SetsThePosition);

    return UNITY_END();
}
