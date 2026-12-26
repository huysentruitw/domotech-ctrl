#include "FilterAvailabilityReporter.h"

#include "Availability.h"

namespace
{
    std::string BuildTopic(const std::string& filterId) noexcept
    {
        return "domo/dev/" + filterId + "/availability";
    }
}

FilterAvailabilityReporter::FilterAvailabilityReporter(const IMqttClient& mqttClient, const MqttStatus& mqttStatus) noexcept
    : m_mqttClient(mqttClient)
    , m_mqttStatus(mqttStatus)
{
}

void FilterAvailabilityReporter::Report(const std::map<std::string, bool>& availabilityByFilterId) noexcept
{
    if (m_mqttStatus.GetState() != MqttState::Connected)
    {
        // The broker may have restarted and lost what it had
        m_publishEverything = true;
        return;
    }

    for (const auto& [id, isAvailable] : availabilityByFilterId)
    {
        const auto published = m_published.find(id);
        if (m_publishEverything || published == m_published.end() || published->second != isAvailable)
            m_mqttClient.Publish(BuildTopic(id).c_str(), isAvailable ? Availability::Online : Availability::Offline, true);
    }

    for (const auto& [id, _] : m_published)
    {
        const bool isRemoved = !availabilityByFilterId.contains(id);
        if (isRemoved)
            m_mqttClient.Publish(BuildTopic(id).c_str(), "", true); // An empty message removes the retained one
    }

    m_published = availabilityByFilterId;
    m_publishEverything = false;
}
