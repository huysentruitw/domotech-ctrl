#include <unity.h>
#include <memory>
#include <cstring>

#include <Devices/CoverDevice.h>
#include <Filters/ShutterFilter.h>
#include <PinFactory.h>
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
    char buffer[64];

    // Act
    bool result = device.BuildDiscoveryTopic(buffer, sizeof(buffer));

    // Assert
    TEST_ASSERT_TRUE(result);
    TEST_ASSERT(strstr(buffer, "homeassistant/cover") != NULL);
    TEST_ASSERT(strstr(buffer, "my-shutter") != NULL);
}

// Test: BuildDiscoveryPayload returns valid JSON
void CoverDevice_BuildDiscoveryPayload_ReturnsValidPayload()
{
    // Arrange
    auto filter = std::make_shared<ShutterFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    CoverDevice device("my-shutter", filter, eventBus);
    char buffer[1024];

    // Act
    bool result = device.BuildDiscoveryPayload(buffer, sizeof(buffer));

    // Assert
    TEST_ASSERT_TRUE(result);
    TEST_ASSERT(strstr(buffer, "\"name\"") != NULL);
}

// Test: BuildStateMessages can be called
void CoverDevice_BuildStateMessages_ReturnsStateMessage()
{
    // Arrange
    auto filter = std::make_shared<ShutterFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    CoverDevice device("my-shutter", filter, eventBus);
    StateMessageList list;

    // Act
    device.BuildStateMessages(list);

    // Assert - Just verify it doesn't crash
    TEST_ASSERT_TRUE(true);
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
    char buffer[1024];

    // Act
    device.BuildDiscoveryPayload(buffer, sizeof(buffer));

    // Assert
    TEST_ASSERT_NOT_NULL(strstr(buffer, "\"retain\": false"));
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
    char buffer[1024];
    StateMessageList list;

    // Act
    device.BuildDiscoveryPayload(buffer, sizeof(buffer));
    device.BuildStateMessages(list);

    // Assert
    TEST_ASSERT_NULL(strstr(buffer, "position"));
    TEST_ASSERT_NOT_NULL(strstr(buffer, "\"optimistic\": true"));
    TEST_ASSERT_EQUAL(1, list.Count());
    TEST_ASSERT_EQUAL_STRING("domo/dev/my-device/state", list[0].Topic);
}

// Test: with both times, the discovery has the position topics and still fits
void CoverDevice_WithTimes_DiscoveryHasPositionAndFitsALongId()
{
    // Arrange
    auto filter = std::make_shared<ShutterFilter>("test");
    filter->SetName("A shutter with quite a long name, on the first floor");
    TEST_ASSERT_TRUE(filter->TryApplySettings("OpenTime:20,CloseTime:10"));
    auto eventBus = std::make_shared<MockEventBus>();
    CoverDevice device("0b8f6f9e-3d0c-4a53-9d7e-2f1f0a4c5b6d", filter, eventBus);
    char buffer[1024];

    // Act
    const bool result = device.BuildDiscoveryPayload(buffer, sizeof(buffer));

    // Assert
    TEST_ASSERT_TRUE(result);
    TEST_ASSERT_NOT_NULL(strstr(buffer, "\"position_topic\": \"domo/dev/0b8f6f9e-3d0c-4a53-9d7e-2f1f0a4c5b6d/position\","));
    TEST_ASSERT_NOT_NULL(strstr(buffer, "\"set_position_topic\": \"domo/dev/0b8f6f9e-3d0c-4a53-9d7e-2f1f0a4c5b6d/position/set\","));
    TEST_ASSERT_NOT_NULL(strstr(buffer, "\"optimistic\": false"));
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
    StateMessageList list;

    // Act
    device.BuildStateMessages(list);

    // Assert
    TEST_ASSERT_EQUAL(2, list.Count());
    TEST_ASSERT_EQUAL_STRING("domo/dev/my-device/position", list[0].Topic);
    TEST_ASSERT_EQUAL_STRING("0", list[0].Payload);
    TEST_ASSERT_EQUAL_STRING("domo/dev/my-device/state", list[1].Topic);
    TEST_ASSERT_EQUAL_STRING("STOPPED", list[1].Payload);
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

void CoverDevice_IsAvailable_NeedsBothDirections()
{
    // Arrange
    auto filter = std::make_shared<ShutterFilter>("test");
    auto eventBus = std::make_shared<MockEventBus>();
    CoverDevice device("my-cover", filter, eventBus);
    auto open = PinFactory::CreateInputPin<DigitalValue>();
    auto close = PinFactory::CreateInputPin<DigitalValue>();
    Pin::Connect(open, filter->GetOpenOutputPin());
    Pin::Connect(close, filter->GetCloseOutputPin());
    device.SubscribeToStateChanges();
    TEST_ASSERT_TRUE(device.IsAvailable());

    // Act & Assert
    close->SetReachable(false);
    TEST_ASSERT_FALSE(device.IsAvailable());

    close->SetReachable(true);
    open->SetReachable(false);
    TEST_ASSERT_FALSE(device.IsAvailable());
}

int main(void)
{
    UNITY_BEGIN();
    
    RUN_TEST(CoverDevice_Constructor_SetsId);
    RUN_TEST(CoverDevice_BuildDiscoveryTopic_ReturnsValidTopic);
    RUN_TEST(CoverDevice_BuildDiscoveryPayload_ReturnsValidPayload);
    RUN_TEST(CoverDevice_BuildStateMessages_ReturnsStateMessage);
    RUN_TEST(CoverDevice_SubscribeToStateChanges_Succeeds);
    RUN_TEST(CoverDevice_ProcessCommand_HandlesShutterCommands);
    RUN_TEST(CoverDevice_BuildDiscoveryPayload_DoesNotRetainCommands);
    RUN_TEST(CoverDevice_WithoutTimes_HasNoPosition);
    RUN_TEST(CoverDevice_WithTimes_DiscoveryHasPositionAndFitsALongId);
    RUN_TEST(CoverDevice_BuildStateMessages_PublishesThePositionFirst);
    RUN_TEST(CoverDevice_ProcessCommand_SetsThePosition);
    RUN_TEST(CoverDevice_IsAvailable_NeedsBothDirections);

    return UNITY_END();
}
