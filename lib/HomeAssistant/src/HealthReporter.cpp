#include "HealthReporter.h"

#include "Availability.h"
#include "JsonEscape.h"

#include <string_view>
#include <utility>

namespace
{
    constexpr const char* StateTopic = "domo/health";

    struct Sensor
    {
        std::string_view Key;
        std::string_view Name;
        std::string_view Properties;
    };

    constexpr Sensor Sensors[] =
    {
        {
            .Key = "silent_modules",
            .Name = "Silent modules",
            .Properties =
                "\"value_template\": \"{{ value_json.silent_modules[:255] }}\"", // Home Assistant rejects a longer state
        },
        {
            .Key = "wifi_signal",
            .Name = "Wi-Fi signal",
            .Properties =
                "\"value_template\": \"{{ value_json.wifi_signal }}\","
                "\"device_class\": \"signal_strength\","
                "\"unit_of_measurement\": \"dBm\","
                "\"state_class\": \"measurement\"",
        },
        {
            .Key = "started_at",
            .Name = "Running since",
            .Properties =
                "\"value_template\": \"{{ value_json.started_at }}\","
                "\"device_class\": \"timestamp\"",
        },
        {
            .Key = "last_restart",
            .Name = "Reason of last restart",
            .Properties = "\"value_template\": \"{{ value_json.last_restart }}\"",
        },
    };

    std::string FormatUtcTime(time_t time) noexcept
    {
        struct tm utc{};
#ifdef _WIN32
        gmtime_s(&utc, &time);
#else
        gmtime_r(&time, &utc);
#endif

        char text[32];
        const size_t length = strftime(text, sizeof(text), "%Y-%m-%dT%H:%M:%S+00:00", &utc);
        return std::string(text, length);
    }

    std::string Quote(std::string_view text) noexcept
    {
        return std::string("\"").append(JsonEscape(text)).append("\"");
    }

    std::string BuildDiscoveryTopic(const Sensor& sensor) noexcept
    {
        return std::string("homeassistant/sensor/domotech_controller_").append(sensor.Key).append("/config");
    }

    std::string BuildDiscoveryPayload(const Sensor& sensor, const ControllerHealth& health) noexcept
    {
        return std::string("{\"unique_id\": \"domotech_controller_").append(sensor.Key)
            .append("\",\"name\": \"").append(sensor.Name)
            .append("\",\"device\": {\"identifiers\": [\"domotech_controller\"], \"name\": \"Domotech Controller\", ")
            .append("\"manufacturer\": \"Domotech\", \"model\": \"Controller\", \"sw_version\": ").append(Quote(health.FirmwareVersion))
            .append("},\"availability_topic\": \"").append(Availability::Topic)
            .append("\",\"state_topic\": \"").append(StateTopic)
            .append("\",\"entity_category\": \"diagnostic\",").append(sensor.Properties)
            .append("}");
    }

    std::string BuildState(const ControllerHealth& health) noexcept
    {
        return std::string("{\"silent_modules\": ").append(Quote(health.SilentModules))
            .append(",\"wifi_signal\": ").append(health.WifiRssi ? std::to_string(*health.WifiRssi) : "null")
            .append(",\"started_at\": ").append(health.StartedAt ? Quote(FormatUtcTime(*health.StartedAt)) : "null")
            .append(",\"last_restart\": ").append(Quote(health.LastRestart))
            .append("}");
    }
}

HealthReporter::HealthReporter(const IMqttClient& mqttClient) noexcept
    : m_mqttClient(mqttClient)
{
}

void HealthReporter::PublishChanges(const ControllerHealth& health, const std::map<std::string, bool>& availabilityByFilterId) noexcept
{
    auto messages = BuildMessages(health, availabilityByFilterId);

    for (const auto& [topic, payload] : messages)
    {
        const auto published = m_published.find(topic);
        if (m_publishEverything || published == m_published.end() || published->second != payload)
            m_mqttClient.Publish(topic.c_str(), payload.c_str(), true);
    }

    for (const auto& [topic, _] : m_published)
    {
        if (!messages.contains(topic))
            m_mqttClient.Publish(topic.c_str(), "", true);
    }

    m_published = std::move(messages);
    m_publishEverything = false;
}

void HealthReporter::PublishEverythingNextTime() noexcept
{
    m_publishEverything = true;
}

HealthReporter::PayloadByTopic HealthReporter::BuildMessages(const ControllerHealth& health, const std::map<std::string, bool>& availabilityByFilterId) noexcept
{
    PayloadByTopic messages;

    for (const auto& sensor : Sensors)
        messages[BuildDiscoveryTopic(sensor)] = BuildDiscoveryPayload(sensor, health);

    messages[StateTopic] = BuildState(health);

    for (const auto& [id, isAvailable] : availabilityByFilterId)
        messages["domo/dev/" + id + "/availability"] = isAvailable ? Availability::Online : Availability::Offline;

    return messages;
}
