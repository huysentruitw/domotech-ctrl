#include <unity.h>

#include <HealthMessages.h>

#include <string>

void setUp(void)
{
}

void tearDown(void)
{
}

void HealthMessages_BuildState_DescribesTheController()
{
    // Arrange
    const ControllerHealth health =
    {
        .FirmwareVersion = "v1.2.3",
        .ModulesNotAnswering = { "A11", "A13" },
        .WifiRssi = -61,
        .StartedAt = 1767225600, // 2026-01-01
        .LastRestart = "power on",
    };

    // Act
    const auto state = HealthMessages::BuildState(health);

    // Assert
    TEST_ASSERT_EQUAL_STRING(
        "{\"silent_modules\": [\"A11\",\"A13\"],\"wifi_signal\": -61,"
        "\"started_at\": \"2026-01-01T00:00:00+00:00\",\"last_restart\": \"power on\"}",
        state.c_str());
}

void HealthMessages_BuildState_WhatIsNotKnownIsNull()
{
    // Act
    const auto state = HealthMessages::BuildState({});

    // Assert
    TEST_ASSERT_EQUAL_STRING(
        "{\"silent_modules\": [],\"wifi_signal\": null,\"started_at\": null,\"last_restart\": \"\"}",
        state.c_str());
}

void HealthMessages_BuildDiscovery_HasASensorPerValue()
{
    // Arrange
    const ControllerHealth health = { .FirmwareVersion = "v1.2.3" };

    // Act
    const auto messages = HealthMessages::BuildDiscovery(health);

    // Assert
    TEST_ASSERT_EQUAL(4, messages.size());
    TEST_ASSERT_EQUAL_STRING("homeassistant/sensor/domotech_controller_silent_modules/config", messages[0].Topic.c_str());
    TEST_ASSERT_EQUAL_STRING(
        "{\"unique_id\": \"domotech_controller_silent_modules\",\"name\": \"Silent modules\","
        "\"device\": {\"identifiers\": [\"domotech_controller\"], \"name\": \"Domotech Controller\", "
        "\"manufacturer\": \"Domotech\", \"model\": \"Controller\", \"sw_version\": \"v1.2.3\"},"
        "\"availability_topic\": \"domo/status\",\"state_topic\": \"domo/health\",\"entity_category\": \"diagnostic\","
        "\"value_template\": \"{{ value_json.silent_modules | length }}\","
        "\"json_attributes_topic\": \"domo/health\","
        "\"json_attributes_template\": \"{{ {'modules': value_json.silent_modules} | tojson }}\","
        "\"state_class\": \"measurement\"}",
        messages[0].Payload.c_str());
    TEST_ASSERT_EQUAL_STRING("homeassistant/sensor/domotech_controller_wifi_signal/config", messages[1].Topic.c_str());
    TEST_ASSERT_EQUAL_STRING("homeassistant/sensor/domotech_controller_started_at/config", messages[2].Topic.c_str());
    TEST_ASSERT_EQUAL_STRING("homeassistant/sensor/domotech_controller_last_restart/config", messages[3].Topic.c_str());
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(HealthMessages_BuildState_DescribesTheController);
    RUN_TEST(HealthMessages_BuildState_WhatIsNotKnownIsNull);
    RUN_TEST(HealthMessages_BuildDiscovery_HasASensorPerValue);

    return UNITY_END();
}
