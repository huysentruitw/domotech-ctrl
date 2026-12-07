#include "Processor.h"

#include <LockGuard.h>

#include <cstring>

#ifndef NATIVE_BUILD
    #include "esp_log.h"
#else
    #define ESP_LOGI(...) {}
#endif

#define TAG "HA_PROC"

Processor::Processor(IMqttClient& client, IEventBus& eventBus, IGraphAccess& graph) noexcept
    : m_syncRoot()
    , m_mqttClient(client)
    , m_eventBus(eventBus)
    , m_graph(graph)
{
}

void Processor::RegisterDevice(const std::shared_ptr<IDevice>& device) noexcept
{
    const std::string_view id = device->GetId();
    ESP_LOGI(TAG, "RegisterDevice (Id: %.*s)", (int)id.length(), id.data());

    // Already add the device to the map, so we don't have to pass the pointer over the FreeRTOS queue
    {
        LockGuard guard(m_syncRoot);
        m_devices.erase(id);
        m_devices.emplace(id, DeviceEntry{ device });
    }

    BridgeEvent event{};
    event.Type = BridgeEvent::Type::CompleteDeviceRegistration;
    event.IdLength = std::min(id.length(), (size_t)sizeof(event.Id));
    memcpy(event.Id, id.data(), event.IdLength);
    m_eventBus.EnqueueEvent(event);
}

void Processor::UnregisterDevice(std::string_view id) noexcept
{
    ESP_LOGI(TAG, "UnregisterDevice (Id: %.*s)", (int)id.length(), id.data());

    BridgeEvent event{};
    event.Type = BridgeEvent::Type::UnregisterDevice;
    event.IdLength = std::min(id.length(), (size_t)sizeof(event.Id));
    memcpy(event.Id, id.data(), event.IdLength);
    m_eventBus.EnqueueEvent(event);
}

void Processor::Process(const BridgeEvent& event) noexcept
{
    switch (event.Type)
    {
        case BridgeEvent::Type::MqttConnected:
            OnMqttConnected();
            break;
        case BridgeEvent::Type::MqttData:
            OnMqttData(event);
            break;
        case BridgeEvent::Type::CompleteDeviceRegistration:
            OnCompleteDeviceRegistration(event);
            break;
        case BridgeEvent::Type::UnregisterDevice:
            OnUnregisterDevice(event);
            break;
        case BridgeEvent::Type::PublishNextDiscovery:
            OnPublishNextDiscovery();
            break;
        case BridgeEvent::Type::PublishState:
            OnPublishState(event);
            break;
        case BridgeEvent::Type::Shutdown:
            OnShutdown();
            break;
    }
}

void Processor::OnMqttConnected() noexcept
{
    ESP_LOGI(TAG, "OnMqttConnected");

    m_mqttClient.Subscribe("domo/dev/#");

    {
        LockGuard guard(m_syncRoot);
        if (m_devices.empty())
            return;

        for (auto& [_, entry] : m_devices)
            entry.discoveryPending = true;
    }

    BridgeEvent event{};
    event.Type = BridgeEvent::Type::PublishNextDiscovery;
    m_eventBus.EnqueueEvent(event);
}

void Processor::OnMqttData(const BridgeEvent& event) noexcept
{
    std::string_view topic(event.Topic, event.TopicLength);
    std::string_view payload(event.Payload, event.PayloadLength);
    ESP_LOGI(TAG, "OnMqttData (Topic: %.*s, Payload: %.*s)", (int)topic.length(), topic.data(), (int)payload.length(), payload.data());

    constexpr std::string_view prefix = "domo/dev/";
    if (!topic.starts_with(prefix))
        return;

    std::string_view rest = topic.substr(prefix.length());

    // Find next slash to separate <id> and <subtopic>
    size_t slashPos = rest.find('/');
    if (slashPos == std::string_view::npos)
        return; // No subtopic -> ignore

    std::string_view id = rest.substr(0, slashPos);
    std::string_view subtopic = rest.substr(slashPos + 1);

    m_graph.RunWithGraphLocked([&]
    {
        if (auto device = TryGetDeviceById(id))
            device->ProcessCommand(subtopic, payload);
    });
}

void Processor::OnCompleteDeviceRegistration(const BridgeEvent& event) noexcept
{
    std::string_view id(event.Id, event.IdLength);
    ESP_LOGI(TAG, "OnCompleteDeviceRegistration (Id: %.*s)", (int)id.length(), id.data());
    PublishDevice(TryGetDeviceById(id), true);
}

void Processor::OnUnregisterDevice(const BridgeEvent& event) noexcept
{
    std::string_view id(event.Id, event.IdLength);
    ESP_LOGI(TAG, "OnUnregisterDevice (Id: %.*s)", (int)id.length(), id.data());

    std::shared_ptr<IDevice> device;
    {
        LockGuard guard(m_syncRoot);
        const auto it = m_devices.find(id);
        if (it == m_devices.end())
            return;

        device = std::move(it->second.device);
        m_devices.erase(it);
    }

    PublishDeviceRemoval(*device);
    ReleaseDevice(device);
}

void Processor::OnPublishNextDiscovery() noexcept
{
    ESP_LOGI(TAG, "OnPublishNextDiscovery");

    bool hasMore = false;
    std::shared_ptr<IDevice> device;

    {
        LockGuard guard(m_syncRoot);
        for (auto& [_, entry] : m_devices)
        {
            if (!entry.discoveryPending)
                continue;

            if (device)
            {
                hasMore = true;
                break;
            }

            entry.discoveryPending = false;
            device = entry.device;
        }
    }

    PublishDevice(std::move(device), false);

    if (hasMore)
    {
        BridgeEvent event{};
        event.Type = BridgeEvent::Type::PublishNextDiscovery;
        m_eventBus.EnqueueEvent(event);
    }
}

void Processor::OnPublishState(const BridgeEvent& event) noexcept
{
    std::string_view id(event.Id, event.IdLength);
    ESP_LOGI(TAG, "OnPublishState (Id: %.*s)", (int)id.length(), id.data());
    m_mqttClient.Publish(event.Topic, event.Payload, event.Retain);
}

void Processor::OnShutdown() noexcept
{
    ESP_LOGI(TAG, "OnShutdown");
}

void Processor::PublishDevice(std::shared_ptr<IDevice> device, bool subscribe) noexcept
{
    if (!device)
        return;

    StateMessageList states;
    m_graph.RunWithGraphLocked([&]
    {
        if (subscribe)
            device->SubscribeToStateChanges();

        device->BuildStateMessages(states);
    });

    PublishDeviceDiscovery(*device);
    PublishStates(states);
    ReleaseDevice(device);
}

void Processor::PublishDeviceDiscovery(const IDevice& device) noexcept
{
    std::string_view id = device.GetId();
    ESP_LOGI(TAG, "PublishDeviceDiscovery (Id: %.*s)", (int)id.length(), id.data());

    char topic[64];
    char payload[640];
    device.BuildDiscoveryTopic(topic, sizeof(topic));
    device.BuildDiscoveryPayload(payload, sizeof(payload));
    m_mqttClient.Publish(topic, payload, false);
}

void Processor::PublishDeviceRemoval(const IDevice& device) noexcept
{
    std::string_view id = device.GetId();
    ESP_LOGI(TAG, "PublishDeviceRemoval (Id: %.*s)", (int)id.length(), id.data());

    char topic[64];
    device.BuildDiscoveryTopic(topic, sizeof(topic));
    m_mqttClient.Publish(topic, "", true);
}

void Processor::PublishStates(const StateMessageList& states) noexcept
{
    for (size_t i = 0; i < states.Count(); i++)
        m_mqttClient.Publish(states[i].Topic, states[i].Payload, states[i].Retain);
}

void Processor::ReleaseDevice(std::shared_ptr<IDevice>& device) noexcept
{
    m_graph.RunWithGraphLocked([&] { device.reset(); });
}

std::shared_ptr<IDevice> Processor::TryGetDeviceById(std::string_view id) const noexcept
{
    LockGuard guard(m_syncRoot);
    auto it = m_devices.find(id);
    return it != m_devices.end() ? it->second.device : nullptr;
}
