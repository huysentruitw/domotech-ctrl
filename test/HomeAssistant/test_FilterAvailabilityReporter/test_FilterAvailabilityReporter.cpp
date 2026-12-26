#include <unity.h>

#include <FilterAvailabilityReporter.h>

#include "../../Mocks/MockMqttClient.h"

#include <memory>

namespace
{
    std::unique_ptr<MqttStatus> mqttStatus;
    std::unique_ptr<MockMqttClient> mqttClient;
    std::unique_ptr<FilterAvailabilityReporter> reporter;

    void AssertRetained(const char* topic, const char* expectedPayload)
    {
        const auto* message = mqttClient->FindPublicationByTopic(topic);
        TEST_ASSERT_NOT_NULL_MESSAGE(message, topic);
        TEST_ASSERT_TRUE(message->retain);
        TEST_ASSERT_EQUAL_STRING(expectedPayload, message->payload.c_str());
    }
}

void setUp(void)
{
    mqttStatus = std::make_unique<MqttStatus>();
    mqttStatus->OnConnected(0);
    mqttClient = std::make_unique<MockMqttClient>();
    reporter = std::make_unique<FilterAvailabilityReporter>(*mqttClient, *mqttStatus);
}

void tearDown(void)
{
    reporter.reset();
    mqttClient.reset();
    mqttStatus.reset();
}

void FilterAvailabilityReporter_FirstReport_PublishesEveryFilter()
{
    // Act
    reporter->Report({ { "lamp", true }, { "shutter", false } });

    // Assert
    AssertRetained("domo/dev/lamp/availability", "online");
    AssertRetained("domo/dev/shutter/availability", "offline");
}

void FilterAvailabilityReporter_NothingChanged_PublishesNothing()
{
    // Arrange
    reporter->Report({ { "lamp", true }, { "shutter", false } });
    mqttClient->ClearAll();

    // Act
    reporter->Report({ { "lamp", true }, { "shutter", false } });

    // Assert
    TEST_ASSERT_EQUAL(0, mqttClient->GetPublicationCount());
}

void FilterAvailabilityReporter_OneFilterChanged_PublishesOnlyThatFilter()
{
    // Arrange
    reporter->Report({ { "lamp", true }, { "shutter", false } });
    mqttClient->ClearAll();

    // Act
    reporter->Report({ { "lamp", true }, { "shutter", true } });

    // Assert
    TEST_ASSERT_EQUAL(1, mqttClient->GetPublicationCount());
    AssertRetained("domo/dev/shutter/availability", "online");
}

void FilterAvailabilityReporter_FilterRemoved_ClearsItsAvailability()
{
    // Arrange
    reporter->Report({ { "lamp", true } });
    mqttClient->ClearAll();

    // Act
    reporter->Report({});

    // Assert
    AssertRetained("domo/dev/lamp/availability", "");
}

void FilterAvailabilityReporter_NotConnected_PublishesNothing()
{
    // Arrange
    mqttStatus->OnDisconnected(1);

    // Act
    reporter->Report({ { "lamp", true } });

    // Assert
    TEST_ASSERT_EQUAL(0, mqttClient->GetPublicationCount());
}

void FilterAvailabilityReporter_ConnectedAgain_PublishesEveryFilterAgain()
{
    // Arrange
    reporter->Report({ { "lamp", true }, { "shutter", false } });
    mqttStatus->OnDisconnected(1);
    reporter->Report({ { "lamp", true }, { "shutter", false } });
    mqttStatus->OnConnected(2);
    mqttClient->ClearAll();

    // Act
    reporter->Report({ { "lamp", true }, { "shutter", false } });

    // Assert
    TEST_ASSERT_EQUAL(2, mqttClient->GetPublicationCount());
}

void FilterAvailabilityReporter_FilterRemovedWithoutConnection_ClearsItsAvailabilityLater()
{
    // Arrange
    reporter->Report({ { "lamp", true } });
    mqttStatus->OnDisconnected(1);
    reporter->Report({});
    mqttStatus->OnConnected(2);
    mqttClient->ClearAll();

    // Act
    reporter->Report({});

    // Assert
    AssertRetained("domo/dev/lamp/availability", "");
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(FilterAvailabilityReporter_FirstReport_PublishesEveryFilter);
    RUN_TEST(FilterAvailabilityReporter_NothingChanged_PublishesNothing);
    RUN_TEST(FilterAvailabilityReporter_OneFilterChanged_PublishesOnlyThatFilter);
    RUN_TEST(FilterAvailabilityReporter_FilterRemoved_ClearsItsAvailability);
    RUN_TEST(FilterAvailabilityReporter_NotConnected_PublishesNothing);
    RUN_TEST(FilterAvailabilityReporter_ConnectedAgain_PublishesEveryFilterAgain);
    RUN_TEST(FilterAvailabilityReporter_FilterRemovedWithoutConnection_ClearsItsAvailabilityLater);

    return UNITY_END();
}
