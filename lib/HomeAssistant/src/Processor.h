#pragma once

#include <IGraphAccess.h>
#include <Lock.h>

#include "BridgeEvent.h"
#include "Devices/Device.h"
#include "IEventBus.h"
#include "IEventProcessor.h"
#include "IMqttClient.h"

#include <memory>
#include <string_view>
#include <unordered_map>

class Processor final : public IEventProcessor
{
public:
    Processor(IMqttClient& mqttClient, IEventBus& eventBus, IGraphAccess& graph) noexcept;

    void RegisterDevice(const std::shared_ptr<IDevice>& device) noexcept;
    void UnregisterDevice(std::string_view id) noexcept;

    void Process(const BridgeEvent& event) noexcept override;

private:
    const Lock m_syncRoot;
    IMqttClient& m_mqttClient;
    IEventBus& m_eventBus;
    IGraphAccess& m_graph;

    struct DeviceEntry
    {
        std::shared_ptr<IDevice> device;
        bool discoveryPending = false;
    };

    std::unordered_map<std::string_view, DeviceEntry> m_devices;

    void OnMqttConnected() noexcept;
    void OnMqttData(const BridgeEvent& event) noexcept;
    void OnCompleteDeviceRegistration(const BridgeEvent& event) noexcept;
    void OnUnregisterDevice(const BridgeEvent& event) noexcept;
    void OnPublishNextDiscovery() noexcept;
    void OnPublishState(const BridgeEvent& event) noexcept;
    void OnShutdown() noexcept;

    void RepublishAllDiscovery() noexcept;

    void PublishDevice(IDevice& device, bool subscribe) noexcept;

    // When the device was replaced or removed in the meantime, this destroys it, which disconnects it from its filter
    void Release(std::shared_ptr<IDevice> device) noexcept;

    void PublishStates(const StateMessageList& states) noexcept;
    void PublishDeviceRemoval(const IDevice& device) noexcept;

    std::shared_ptr<IDevice> TryGetDeviceById(std::string_view id) const noexcept;
};
