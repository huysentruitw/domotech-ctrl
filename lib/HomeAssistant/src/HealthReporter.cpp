#include "HealthReporter.h"

#include "Availability.h"
#include "JsonEscape.h"

#include <utility>

namespace
{
    constexpr const char* StateTopic = "domo/health";
    constexpr std::string_view ControllerId = "domotech_controller";

    std::string Quote(std::string_view text) noexcept
    {
        return std::string("\"").append(JsonEscape(text)).append("\"");
    }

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

    struct Sensor
    {
        std::string_view Key; // Also in the unique_id, so Home Assistant sees a renamed key as another sensor
        std::string_view Name;
        std::string_view TemplateSuffix;
        std::string_view ExtraProperties;
        std::string (*BuildValue)(const ControllerHealth& health) noexcept;
    };

    constexpr Sensor Sensors[] =
    {
        {
            .Key = "modules_not_answering",
            .Name = "Modules not answering",
            .TemplateSuffix = "[:255]", // Home Assistant rejects a longer state
            .ExtraProperties = "",
            .BuildValue = [](const ControllerHealth& health) noexcept { return Quote(health.ModulesNotAnswering); },
        },
        {
            .Key = "wifi_signal",
            .Name = "Wi-Fi signal",
            .TemplateSuffix = "",
            .ExtraProperties =
                ",\"device_class\": \"signal_strength\""
                ",\"unit_of_measurement\": \"dBm\""
                ",\"state_class\": \"measurement\"",
            .BuildValue = [](const ControllerHealth& health) noexcept
            {
                return health.WifiRssi ? std::to_string(*health.WifiRssi) : "null";
            },
        },
        {
            .Key = "started_at",
            .Name = "Running since",
            .TemplateSuffix = "",
            .ExtraProperties = ",\"device_class\": \"timestamp\"",
            .BuildValue = [](const ControllerHealth& health) noexcept
            {
                return health.StartedAt ? Quote(FormatUtcTime(*health.StartedAt)) : "null";
            },
        },
        {
            .Key = "last_restart",
            .Name = "Reason of last restart",
            .TemplateSuffix = "",
            .ExtraProperties = "",
            .BuildValue = [](const ControllerHealth& health) noexcept { return Quote(health.LastRestart); },
        },
    };

    std::string BuildUniqueId(const Sensor& sensor) noexcept
    {
        return std::string(ControllerId).append("_").append(sensor.Key);
    }

    std::string BuildDiscoveryTopic(const Sensor& sensor) noexcept
    {
        return std::string("homeassistant/sensor/").append(BuildUniqueId(sensor)).append("/config");
    }

    std::string BuildDiscoveryPayload(const Sensor& sensor, std::string_view firmwareVersion) noexcept
    {
        return std::string("{\"unique_id\": \"").append(BuildUniqueId(sensor))
            .append("\",\"name\": \"").append(sensor.Name)
            .append("\",\"device\": {\"identifiers\": [\"").append(ControllerId).append("\"], \"name\": \"Domotech Controller\", ")
            .append("\"manufacturer\": \"Domotech\", \"model\": \"Controller\", \"sw_version\": ").append(Quote(firmwareVersion))
            .append("},\"availability_topic\": \"").append(Availability::Topic)
            .append("\",\"state_topic\": \"").append(StateTopic)
            .append("\",\"entity_category\": \"diagnostic\"")
            .append(",\"value_template\": \"{{ value_json.").append(sensor.Key).append(sensor.TemplateSuffix).append(" }}\"")
            .append(sensor.ExtraProperties)
            .append("}");
    }

    std::string BuildState(const ControllerHealth& health) noexcept
    {
        std::string state;
        for (const auto& sensor : Sensors)
        {
            state.append(state.empty() ? "{" : ",");
            state.append(Quote(sensor.Key)).append(": ").append(sensor.BuildValue(health));
        }

        state.append("}");
        return state;
    }
}

HealthReporter::HealthReporter(const IMqttClient& mqttClient, const MqttStatus& mqttStatus, std::string_view firmwareVersion) noexcept
    : m_mqttClient(mqttClient)
    , m_mqttStatus(mqttStatus)
    , m_firmwareVersion(firmwareVersion)
{
}

void HealthReporter::Report(const ControllerHealth& health) noexcept
{
    if (m_mqttStatus.GetState() != MqttState::Connected)
    {
        // The broker may have restarted and lost what it had, so start over on the next connection
        m_publishedState.reset();
        return;
    }

    if (!m_publishedState)
        PublishDiscovery();

    auto state = BuildState(health);
    if (state == m_publishedState)
        return;

    m_mqttClient.Publish(StateTopic, state.c_str(), true);
    m_publishedState = std::move(state);
}

void HealthReporter::PublishDiscovery() const noexcept
{
    // Retained, unlike the discovery of the filters: `Processor` repeats that when Home Assistant restarts, this class
    // does not notice a restart
    for (const auto& sensor : Sensors)
        m_mqttClient.Publish(BuildDiscoveryTopic(sensor).c_str(), BuildDiscoveryPayload(sensor, m_firmwareVersion).c_str(), true);
}
