#pragma once

#include "EventBus.h"
#include "IHealthSource.h"
#include "MqttClient.h"
#include "MqttStatus.h"
#include "Processor.h"

#include <Filter.h>
#include <IBridge.h>
#include <IGraphAccess.h>

#include <memory>

class HomeAssistantBridge final : public IBridge
{
public:
    void Init(const char* uri, const char* username, const char* password, IGraphAccess& graph, IHealthSource& healthSource) noexcept;
    void Connect() noexcept;

    bool RegisterAsDevice(std::weak_ptr<Filter> filter) noexcept override;
    bool UnregisterAsDevice(std::weak_ptr<Filter> filter) noexcept override;
    void OnModuleHealthChanged() noexcept override;

    // The connection to the MQTT broker; "not started" before Connect
    const MqttStatus& GetMqttStatus() const noexcept { return m_mqttStatus; }

private:
    MqttStatus m_mqttStatus; // Before m_mqttClient, which writes to it until destroyed
    std::shared_ptr<Processor> m_processor;
    std::shared_ptr<EventBus> m_eventBus;
    std::shared_ptr<MqttClient> m_mqttClient;

    void StartPublishingHealth() noexcept;
};
