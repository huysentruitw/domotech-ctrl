#pragma once

#include "EventBus.h"
#include "HealthReporter.h"
#include "MqttClient.h"
#include "MqttStatus.h"
#include "Processor.h"

#include <Filter.h>
#include <IBridge.h>
#include <IGraphAccess.h>

#include <memory>
#include <string_view>

class HomeAssistantBridge final : public IBridge
{
public:
    void Init(const char* uri, const char* username, const char* password, std::string_view firmwareVersion, IGraphAccess& graph) noexcept;
    void Connect() noexcept;

    bool RegisterAsDevice(std::weak_ptr<Filter> filter) noexcept override;
    bool UnregisterAsDevice(std::weak_ptr<Filter> filter) noexcept override;

    void ReportHealth(const ControllerHealth& health) noexcept;

    // The connection to the MQTT broker; "not started" before Connect
    const MqttStatus& GetMqttStatus() const noexcept { return m_mqttStatus; }

private:
    MqttStatus m_mqttStatus; // Before m_mqttClient, which writes to it until destroyed, and m_healthReporter
    std::shared_ptr<Processor> m_processor;
    std::shared_ptr<EventBus> m_eventBus;
    std::shared_ptr<MqttClient> m_mqttClient;
    std::unique_ptr<HealthReporter> m_healthReporter;
};
