#pragma once

#include "IMqttClient.h"
#include "MqttStatus.h"

#include <cstdint>
#include <ctime>
#include <optional>
#include <string>
#include <string_view>

struct ControllerHealth
{
    std::string ModulesNotAnswering;
    std::optional<int8_t> WifiRssi;
    std::optional<time_t> StartedAt;
    std::string LastRestart;
};

// Shows the controller as a device in Home Assistant, with a sensor for each part of its health
class HealthReporter final
{
public:
    HealthReporter(const IMqttClient& mqttClient, const MqttStatus& mqttStatus, std::string_view firmwareVersion) noexcept;

    // Publishes what the broker does not have yet; does nothing while there is no connection
    void Report(const ControllerHealth& health) noexcept;

private:
    const IMqttClient& m_mqttClient;
    const MqttStatus& m_mqttStatus;
    const std::string m_firmwareVersion;
    std::optional<std::string> m_publishedState; // Empty until something is published on the current connection

    void PublishDiscovery() const noexcept;
};
