#include <unity.h>

#include <HealthReporter.h>

#include "../../Mocks/MockMqttClient.h"

#include <memory>

namespace
{
    const ControllerHealth Health =
    {
        .FirmwareVersion = "v1.2.3",
        .SilentModules = "A11, A13",
        .WifiRssi = -61,
        .StartedAt = 1767225600, // 2026-01-01
        .LastRestart = "power on",
    };

    std::unique_ptr<MockMqttClient> mqttClient;
    std::unique_ptr<HealthReporter> reporter;
}

void setUp(void)
{
    mqttClient = std::make_unique<MockMqttClient>();
    reporter = std::make_unique<HealthReporter>(*mqttClient);
}

void tearDown(void)
{
    reporter.reset();
    mqttClient.reset();
}

void PublishChanges_FirstTime_PublishesTheSensors()
{
    // Act
    reporter->PublishChanges(Health, {});

    // Assert
    const auto* discovery = mqttClient->FindPublicationByTopic("homeassistant/sensor/domotech_controller_silent_modules/config");
    TEST_ASSERT_NOT_NULL(discovery);
    TEST_ASSERT_TRUE(discovery->retain);
    TEST_ASSERT_EQUAL_STRING(
        "{\"unique_id\": \"domotech_controller_silent_modules\",\"name\": \"Silent modules\","
        "\"device\": {\"identifiers\": [\"domotech_controller\"], \"name\": \"Domotech Controller\", "
        "\"manufacturer\": \"Domotech\", \"model\": \"Controller\", \"sw_version\": \"v1.2.3\"},"
        "\"availability_topic\": \"domo/status\",\"state_topic\": \"domo/health\",\"entity_category\": \"diagnostic\","
        "\"value_template\": \"{{ value_json.silent_modules[:255] }}\"}",
        discovery->payload.c_str());
    TEST_ASSERT_TRUE(mqttClient->HasPublicationWithTopic("homeassistant/sensor/domotech_controller_wifi_signal/config"));
    TEST_ASSERT_TRUE(mqttClient->HasPublicationWithTopic("homeassistant/sensor/domotech_controller_started_at/config"));
    TEST_ASSERT_TRUE(mqttClient->HasPublicationWithTopic("homeassistant/sensor/domotech_controller_last_restart/config"));

    const auto* state = mqttClient->FindPublicationByTopic("domo/health");
    TEST_ASSERT_NOT_NULL(state);
    TEST_ASSERT_TRUE(state->retain);
    TEST_ASSERT_EQUAL_STRING(
        "{\"silent_modules\": \"A11, A13\",\"wifi_signal\": -61,"
        "\"started_at\": \"2026-01-01T00:00:00+00:00\",\"last_restart\": \"power on\"}",
        state->payload.c_str());
}

void PublishChanges_UnknownValues_AreNull()
{
    // Act
    reporter->PublishChanges({ .SilentModules = "none", .LastRestart = "unknown" }, {});

    // Assert
    TEST_ASSERT_EQUAL_STRING(
        "{\"silent_modules\": \"none\",\"wifi_signal\": null,\"started_at\": null,\"last_restart\": \"unknown\"}",
        mqttClient->FindPublicationByTopic("domo/health")->payload.c_str());
}

void PublishChanges_PublishesOnlyWhatChanged()
{
    // Arrange
    reporter->PublishChanges(Health, {});
    mqttClient->ClearAll();

    // Act & Assert
    reporter->PublishChanges(Health, {});
    TEST_ASSERT_EQUAL(0, mqttClient->GetPublicationCount());

    auto changed = Health;
    changed.SilentModules = "none";
    reporter->PublishChanges(changed, {});
    TEST_ASSERT_EQUAL(1, mqttClient->GetPublicationCount());
    TEST_ASSERT_EQUAL_STRING("domo/health", mqttClient->GetPublicationAt(0).topic.c_str());
}

void PublishEverythingNextTime_PublishesUnchangedMessagesAgain()
{
    // Arrange
    reporter->PublishChanges(Health, {});
    const auto count = mqttClient->GetPublicationCount();
    mqttClient->ClearAll();

    // Act
    reporter->PublishEverythingNextTime();
    reporter->PublishChanges(Health, {});

    // Assert
    TEST_ASSERT_EQUAL(count, mqttClient->GetPublicationCount());
}

void PublishChanges_PublishesTheAvailabilityOfEachFilter()
{
    // Act
    reporter->PublishChanges(Health, { { "lamp", true }, { "shutter", false } });

    // Assert
    TEST_ASSERT_EQUAL_STRING("online", mqttClient->FindPublicationByTopic("domo/dev/lamp/availability")->payload.c_str());
    TEST_ASSERT_EQUAL_STRING("offline", mqttClient->FindPublicationByTopic("domo/dev/shutter/availability")->payload.c_str());
}

void PublishChanges_RemovedFilter_ClearsItsAvailability()
{
    // Arrange
    reporter->PublishChanges(Health, { { "lamp", true } });
    mqttClient->ClearAll();

    // Act
    reporter->PublishChanges(Health, {});

    // Assert
    const auto* availability = mqttClient->FindPublicationByTopic("domo/dev/lamp/availability");
    TEST_ASSERT_NOT_NULL(availability);
    TEST_ASSERT_EQUAL_STRING("", availability->payload.c_str());
    TEST_ASSERT_TRUE(availability->retain);
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(PublishChanges_FirstTime_PublishesTheSensors);
    RUN_TEST(PublishChanges_UnknownValues_AreNull);
    RUN_TEST(PublishChanges_PublishesOnlyWhatChanged);
    RUN_TEST(PublishEverythingNextTime_PublishesUnchangedMessagesAgain);
    RUN_TEST(PublishChanges_PublishesTheAvailabilityOfEachFilter);
    RUN_TEST(PublishChanges_RemovedFilter_ClearsItsAvailability);

    return UNITY_END();
}
