#include "HealthMessages.h"

#include "Availability.h"
#include "JsonEscape.h"

#include <string_view>

namespace
{
    struct Sensor
    {
        std::string_view Key;
        std::string_view Name;
        std::string_view Properties;
    };

    // A null in the state becomes "None" in a template, which Home Assistant shows as unknown
    constexpr Sensor Sensors[] =
    {
        {
            .Key = "silent_modules",
            .Name = "Silent modules",
            .Properties =
                "\"value_template\": \"{{ value_json.silent_modules | length }}\","
                "\"json_attributes_topic\": \"domo/health\","
                "\"json_attributes_template\": \"{{ {'modules': value_json.silent_modules} | tojson }}\","
                "\"state_class\": \"measurement\"",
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
}

std::vector<HealthMessages::Message> HealthMessages::BuildDiscovery(const ControllerHealth& health) noexcept
{
    std::vector<Message> messages;
    for (const auto& sensor : Sensors)
    {
        messages.push_back({
            .Topic = std::string("homeassistant/sensor/domotech_controller_").append(sensor.Key).append("/config"),
            .Payload = std::string("{\"unique_id\": \"domotech_controller_").append(sensor.Key)
                .append("\",\"name\": \"").append(sensor.Name)
                .append("\",\"device\": {\"identifiers\": [\"domotech_controller\"], \"name\": \"Domotech Controller\", ")
                .append("\"manufacturer\": \"Domotech\", \"model\": \"Controller\", \"sw_version\": ").append(Quote(health.FirmwareVersion))
                .append("},\"availability_topic\": \"").append(Availability::Topic)
                .append("\",\"state_topic\": \"").append(StateTopic)
                .append("\",\"entity_category\": \"diagnostic\",").append(sensor.Properties)
                .append("}"),
        });
    }

    return messages;
}

std::string HealthMessages::BuildState(const ControllerHealth& health) noexcept
{
    std::string modules;
    for (const auto& id : health.ModulesNotAnswering)
        modules.append(modules.empty() ? "" : ",").append(Quote(id));

    return std::string("{\"silent_modules\": [").append(modules)
        .append("],\"wifi_signal\": ").append(health.WifiRssi ? std::to_string(*health.WifiRssi) : "null")
        .append(",\"started_at\": ").append(health.StartedAt ? Quote(FormatUtcTime(*health.StartedAt)) : "null")
        .append(",\"last_restart\": ").append(Quote(health.LastRestart))
        .append("}");
}
