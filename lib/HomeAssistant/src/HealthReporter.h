#pragma once

#include "IMqttClient.h"

#include <cstdint>
#include <ctime>
#include <map>
#include <optional>
#include <string>

struct ControllerHealth
{
    std::string FirmwareVersion;
    std::string SilentModules;
    std::optional<int8_t> WifiRssi;
    std::optional<time_t> StartedAt;
    std::string LastRestart;
};

// Publishes the health of the controller, and which filters are available, to Home Assistant
class HealthReporter final
{
public:
    explicit HealthReporter(const IMqttClient& mqttClient) noexcept;

    void PublishChanges(const ControllerHealth& health, const std::map<std::string, bool>& availabilityByFilterId) noexcept;
    void PublishEverythingNextTime() noexcept;

private:
    using PayloadByTopic = std::map<std::string, std::string>;

    const IMqttClient& m_mqttClient;
    PayloadByTopic m_published;
    bool m_publishEverything = true;

    static PayloadByTopic BuildMessages(const ControllerHealth& health, const std::map<std::string, bool>& availabilityByFilterId) noexcept;
};
