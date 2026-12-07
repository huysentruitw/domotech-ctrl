#include <unity.h>

#include <BridgeEvent.h>

#include <string>

void setUp(void)
{
}

void tearDown(void)
{
}

// Test: MqttData exposes the topic and payload
void BridgeEvent_MqttData_ExposesTopicAndPayload()
{
    // Act
    const auto event = BridgeEvent::MqttData("domo/dev/lamp/set", "ON");

    // Assert
    TEST_ASSERT_TRUE(event.has_value());
    TEST_ASSERT_EQUAL(BridgeEvent::Type::MqttData, event->GetType());
    TEST_ASSERT_TRUE(event->GetTopic() == "domo/dev/lamp/set");
    TEST_ASSERT_TRUE(event->GetPayload() == "ON");
}

// Test: MqttData rejects a topic that doesn't fit
void BridgeEvent_MqttData_OversizedTopic_ReturnsNothing()
{
    // Act
    const auto event = BridgeEvent::MqttData(std::string(65, 'x'), "ON");

    // Assert
    TEST_ASSERT_FALSE(event.has_value());
}

// Test: MqttData rejects a payload that doesn't fit
void BridgeEvent_MqttData_OversizedPayload_ReturnsNothing()
{
    // Act
    const auto event = BridgeEvent::MqttData("domo/dev/lamp/set", std::string(17, 'x'));

    // Assert
    TEST_ASSERT_FALSE(event.has_value());
}

// Test: MqttData accepts a topic and payload that exactly fit
void BridgeEvent_MqttData_MaximumSizes_KeepsEverything()
{
    // Arrange
    const std::string topic(64, 't');
    const std::string payload(16, 'p');

    // Act
    const auto event = BridgeEvent::MqttData(topic, payload);

    // Assert
    TEST_ASSERT_TRUE(event.has_value());
    TEST_ASSERT_TRUE(event->GetTopic() == topic);
    TEST_ASSERT_TRUE(event->GetPayload() == payload);
}

// Test: PublishState exposes the device id and has no payload
void BridgeEvent_PublishState_ExposesDeviceId()
{
    // Act
    const auto event = BridgeEvent::PublishState("lamp");

    // Assert
    TEST_ASSERT_EQUAL(BridgeEvent::Type::PublishState, event.GetType());
    TEST_ASSERT_TRUE(event.GetDeviceId() == "lamp");
    TEST_ASSERT_TRUE(event.GetPayload().empty());
}

// Test: Events without data have an empty device id
void BridgeEvent_Shutdown_HasNoData()
{
    // Act
    const auto event = BridgeEvent::Shutdown();

    // Assert
    TEST_ASSERT_EQUAL(BridgeEvent::Type::Shutdown, event.GetType());
    TEST_ASSERT_TRUE(event.GetDeviceId().empty());
    TEST_ASSERT_TRUE(event.GetPayload().empty());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(BridgeEvent_MqttData_ExposesTopicAndPayload);
    RUN_TEST(BridgeEvent_MqttData_OversizedTopic_ReturnsNothing);
    RUN_TEST(BridgeEvent_MqttData_OversizedPayload_ReturnsNothing);
    RUN_TEST(BridgeEvent_MqttData_MaximumSizes_KeepsEverything);
    RUN_TEST(BridgeEvent_PublishState_ExposesDeviceId);
    RUN_TEST(BridgeEvent_Shutdown_HasNoData);
    return UNITY_END();
}
