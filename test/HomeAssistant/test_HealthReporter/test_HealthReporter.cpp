#include <unity.h>

#include <HealthReporter.h>

#include "../../Mocks/MockMqttClient.h"

#include <memory>
#include <string>

namespace
{
    const ControllerHealth Health =
    {
        .ModulesNotAnswering = "A11, A13",
        .WifiRssi = -61,
        .StartedAt = 1767225600, // 2026-01-01
        .LastRestart = "power on",
    };

    std::unique_ptr<MqttStatus> mqttStatus;
    std::unique_ptr<MockMqttClient> mqttClient;
    std::unique_ptr<HealthReporter> reporter;

    void AssertRetained(const char* topic, const std::string& expectedPayload)
    {
        const auto* message = mqttClient->FindPublicationByTopic(topic);
        TEST_ASSERT_NOT_NULL_MESSAGE(message, topic);
        TEST_ASSERT_TRUE(message->retain);
        TEST_ASSERT_EQUAL_STRING(expectedPayload.c_str(), message->payload.c_str());
    }

    std::string DiscoveryPayload(const std::string& key, const std::string& name, const std::string& properties)
    {
        return "{\"unique_id\": \"domotech_controller_" + key + "\",\"name\": \"" + name + "\","
            "\"device\": {\"identifiers\": [\"domotech_controller\"], \"name\": \"Domotech Controller\", "
            "\"manufacturer\": \"Domotech\", \"model\": \"Controller\", \"sw_version\": \"v1.2.3\"},"
            "\"availability_topic\": \"domo/status\",\"state_topic\": \"domo/health\",\"entity_category\": \"diagnostic\","
            + properties + "}";
    }
}

void setUp(void)
{
    mqttStatus = std::make_unique<MqttStatus>();
    mqttStatus->OnConnected(0);
    mqttClient = std::make_unique<MockMqttClient>();
    reporter = std::make_unique<HealthReporter>(*mqttClient, *mqttStatus, "v1.2.3");
}

void tearDown(void)
{
    reporter.reset();
    mqttClient.reset();
    mqttStatus.reset();
}

void HealthReporter_FirstReport_PublishesDiscoveryOfEverySensor()
{
    // Act
    reporter->Report(Health);

    // Assert
    AssertRetained("homeassistant/sensor/domotech_controller_modules_not_answering/config",
        DiscoveryPayload("modules_not_answering", "Modules not answering",
            "\"value_template\": \"{{ value_json.modules_not_answering[:255] }}\""));
    AssertRetained("homeassistant/sensor/domotech_controller_wifi_signal/config",
        DiscoveryPayload("wifi_signal", "Wi-Fi signal",
            "\"value_template\": \"{{ value_json.wifi_signal }}\",\"device_class\": \"signal_strength\","
            "\"unit_of_measurement\": \"dBm\",\"state_class\": \"measurement\""));
    AssertRetained("homeassistant/sensor/domotech_controller_started_at/config",
        DiscoveryPayload("started_at", "Running since",
            "\"value_template\": \"{{ value_json.started_at }}\",\"device_class\": \"timestamp\""));
    AssertRetained("homeassistant/sensor/domotech_controller_last_restart/config",
        DiscoveryPayload("last_restart", "Reason of last restart",
            "\"value_template\": \"{{ value_json.last_restart }}\""));
}

void HealthReporter_FirstReport_PublishesTheState()
{
    // Act
    reporter->Report(Health);

    // Assert
    AssertRetained("domo/health",
        "{\"modules_not_answering\": \"A11, A13\",\"wifi_signal\": -61,"
        "\"started_at\": \"2026-01-01T00:00:00+00:00\",\"last_restart\": \"power on\"}");
}

void HealthReporter_UnknownValues_AreNull()
{
    // Act
    reporter->Report({ .ModulesNotAnswering = "none", .LastRestart = "unknown" });

    // Assert
    AssertRetained("domo/health",
        "{\"modules_not_answering\": \"none\",\"wifi_signal\": null,\"started_at\": null,\"last_restart\": \"unknown\"}");
}

void HealthReporter_NothingChanged_PublishesNothing()
{
    // Arrange
    reporter->Report(Health);
    mqttClient->ClearAll();

    // Act
    reporter->Report(Health);

    // Assert
    TEST_ASSERT_EQUAL(0, mqttClient->GetPublicationCount());
}

void HealthReporter_HealthChanged_PublishesOnlyTheState()
{
    // Arrange
    reporter->Report(Health);
    mqttClient->ClearAll();

    auto changed = Health;
    changed.ModulesNotAnswering = "none";

    // Act
    reporter->Report(changed);

    // Assert
    TEST_ASSERT_EQUAL(1, mqttClient->GetPublicationCount());
    TEST_ASSERT_EQUAL_STRING("domo/health", mqttClient->GetPublicationAt(0).topic.c_str());
}

void HealthReporter_NotConnected_PublishesNothing()
{
    // Arrange
    mqttStatus->OnDisconnected(1);

    // Act
    reporter->Report(Health);

    // Assert
    TEST_ASSERT_EQUAL(0, mqttClient->GetPublicationCount());
}

void HealthReporter_ConnectedAgain_PublishesEverythingAgain()
{
    // Arrange
    reporter->Report(Health);
    const auto everything = mqttClient->GetPublicationCount();
    mqttStatus->OnDisconnected(1);
    reporter->Report(Health);
    mqttStatus->OnConnected(2);
    mqttClient->ClearAll();

    // Act
    reporter->Report(Health);

    // Assert
    TEST_ASSERT_EQUAL(5, everything);
    TEST_ASSERT_EQUAL(everything, mqttClient->GetPublicationCount());
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(HealthReporter_FirstReport_PublishesDiscoveryOfEverySensor);
    RUN_TEST(HealthReporter_FirstReport_PublishesTheState);
    RUN_TEST(HealthReporter_UnknownValues_AreNull);
    RUN_TEST(HealthReporter_NothingChanged_PublishesNothing);
    RUN_TEST(HealthReporter_HealthChanged_PublishesOnlyTheState);
    RUN_TEST(HealthReporter_NotConnected_PublishesNothing);
    RUN_TEST(HealthReporter_ConnectedAgain_PublishesEverythingAgain);

    return UNITY_END();
}
