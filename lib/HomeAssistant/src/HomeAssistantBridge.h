#pragma once

#include "EventBus.h"
#include "MqttClient.h"
#include "Processor.h"

#include <Filter.h>
#include <IBridge.h>
#include <Lock.h>

#include <memory>

class HomeAssistantBridge final : public IBridge
{
public:
    // graphLock: the lock that guards the filter/pin graph (Manager::GetSyncRoot())
    void Init(const char* uri, const char* username, const char* password, const Lock* graphLock = nullptr) noexcept;
    bool RegisterAsDevice(std::weak_ptr<Filter> filter) noexcept override;
    bool UnregisterAsDevice(std::weak_ptr<Filter> filter) noexcept override;

private:
    std::shared_ptr<Processor> m_processor;
    std::shared_ptr<EventBus> m_eventBus;
    std::shared_ptr<MqttClient> m_mqttClient;
};
