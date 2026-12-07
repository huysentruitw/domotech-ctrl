#pragma once

#include <Lock.h>
#include <StringHash.h>

#include "BridgeEvent.h"
#include "Devices/Device.h"
#include "IEventBus.h"
#include "IEventProcessor.h"
#include "IMqttClient.h"

#include <memory>
#include <queue>
#include <unordered_map>

class Processor final : public IEventProcessor
{
public:
    // graphLock guards the filter/pin graph (the Manager's lock). Device commands, subscriptions,
    // state reads and device destruction run under it, because the process task changes the same
    // pins concurrently. May be null when nothing else touches the graph (tests).
    Processor(IMqttClient& mqttClient, IEventBus& eventBus, const Lock* graphLock = nullptr) noexcept;

    void RegisterDevice(const std::shared_ptr<IDevice>& device) noexcept;
    void UnregisterDevice(std::string_view id) noexcept;

    void Process(const BridgeEvent& event) noexcept override;

private:
    const Lock m_syncRoot;
    const Lock* const m_graphLock;
    IMqttClient& m_mqttClient;
    IEventBus& m_eventBus;
    std::unordered_map<std::string, std::shared_ptr<IDevice>, StringHash, std::equal_to<>> m_devices;
    std::queue<std::string> m_discoveryQueue;

    void OnMqttConnected() noexcept;
    void OnMqttData(const BridgeEvent& event) noexcept;
    void OnCompleteDeviceRegistration(const BridgeEvent& event) noexcept;
    void OnUnregisterDevice(const BridgeEvent& event) noexcept;
    void OnPublishNextDiscovery() noexcept;
    void OnPublishState(const BridgeEvent& event) noexcept;
    void OnShutdown() noexcept;

    void PublishDevice(std::string_view id) noexcept;
    void PublishDeviceRemoval(const IDevice& device) noexcept;

    std::shared_ptr<IDevice> TryGetDeviceById(std::string_view id) const noexcept;
};
