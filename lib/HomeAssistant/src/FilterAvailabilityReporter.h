#pragma once

#include "IMqttClient.h"
#include "MqttStatus.h"

#include <map>
#include <string>

// Tells Home Assistant which filters are available, on the second availability topic of their devices
class FilterAvailabilityReporter final
{
public:
    FilterAvailabilityReporter(const IMqttClient& mqttClient, const MqttStatus& mqttStatus) noexcept;

    // Publishes what the broker does not have yet; does nothing while there is no connection
    void Report(const std::map<std::string, bool>& availabilityByFilterId) noexcept;

private:
    const IMqttClient& m_mqttClient;
    const MqttStatus& m_mqttStatus;
    std::map<std::string, bool> m_published; // Kept without a connection, to clear the topic of a filter removed meanwhile
    bool m_publishEverything = true;
};
