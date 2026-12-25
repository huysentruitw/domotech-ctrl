#include "Processor.h"
#include "Availability.h"
#include "HealthMessages.h"

#include <LockGuard.h>

#include <vector>

#ifndef NATIVE_BUILD
    #include "esp_log.h"
#else
    #define ESP_LOGI(...) {}
    #define ESP_LOGD(...) {}
    #define ESP_LOGW(...) {}
#endif

#define TAG "HA_PROC"

namespace
{
    constexpr const char* HomeAssistantStatusTopic = "homeassistant/status";
}

Processor::Processor(IMqttClient& client, IEventBus& eventBus, IGraphAccess& graph, IHealthSource& healthSource) noexcept
    : m_syncRoot()
    , m_mqttClient(client)
    , m_eventBus(eventBus)
    , m_graph(graph)
    , m_healthSource(healthSource)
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

    m_eventBus.EnqueueEvent(BridgeEvent::CompleteDeviceRegistration(id));
}

void Processor::UnregisterDevice(std::string_view id) noexcept
{
    ESP_LOGI(TAG, "UnregisterDevice (Id: %.*s)", (int)id.length(), id.data());

    m_eventBus.EnqueueEvent(BridgeEvent::UnregisterDevice(id));
}

void Processor::Process(const BridgeEvent& event) noexcept
{
    switch (event.GetType())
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
        case BridgeEvent::Type::PublishHealth:
            OnPublishHealth();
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
    m_mqttClient.Subscribe(HomeAssistantStatusTopic);
    m_mqttClient.Publish(Availability::Topic, Availability::Online, true);

    PublishController();
    RepublishAllDiscovery();
}

void Processor::RepublishAllDiscovery() noexcept
{
    {
        LockGuard guard(m_syncRoot);
        if (m_devices.empty())
            return;

        for (auto& [_, entry] : m_devices)
            entry.discoveryPending = true;
    }

    m_eventBus.EnqueueEvent(BridgeEvent::PublishNextDiscovery());
}

void Processor::OnMqttData(const BridgeEvent& event) noexcept
{
    std::string_view topic = event.GetTopic();
    std::string_view payload = event.GetPayload();
    ESP_LOGD(TAG, "OnMqttData (Topic: %.*s, Payload: %.*s)", (int)topic.length(), topic.data(), (int)payload.length(), payload.data());

    if (topic == HomeAssistantStatusTopic)
    {
        if (payload == "online")
        {
            PublishController();
            RepublishAllDiscovery();
        }
        return;
    }

    // A retained command was given some time ago and may have been overruled since, for example with a wall button.
    // The broker sends it again on every reconnect, so carrying it out would switch things out of nowhere.
    if (event.IsRetained())
        return;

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
    std::string_view id = event.GetDeviceId();
    ESP_LOGI(TAG, "OnCompleteDeviceRegistration (Id: %.*s)", (int)id.length(), id.data());
    if (auto device = TryGetDeviceById(id))
        PublishDevice(*device, true);
}

void Processor::OnUnregisterDevice(const BridgeEvent& event) noexcept
{
    std::string_view id = event.GetDeviceId();
    ESP_LOGI(TAG, "OnUnregisterDevice (Id: %.*s)", (int)id.length(), id.data());
    if (auto device = TryGetDeviceById(id))
    {
        PublishDeviceRemoval(*device);

        LockGuard guard(m_syncRoot);
        const auto it = m_devices.find(id);
        if (it != m_devices.end())
            m_devices.erase(it);
    }
}

void Processor::OnPublishNextDiscovery() noexcept
{
    ESP_LOGD(TAG, "OnPublishNextDiscovery");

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

    if (device)
        PublishDevice(*device, false);

    if (hasMore)
        m_eventBus.EnqueueEvent(BridgeEvent::PublishNextDiscovery());
}

void Processor::OnPublishState(const BridgeEvent& event) noexcept
{
    std::string_view id = event.GetDeviceId();
    ESP_LOGD(TAG, "OnPublishState (Id: %.*s)", (int)id.length(), id.data());

    StateMessageList states;
    m_graph.RunWithGraphLocked([&]
    {
        if (auto device = TryGetDeviceById(id))
            device->BuildStateMessages(states);
    });

    PublishStates(states);
}

void Processor::OnPublishHealth() noexcept
{
    ESP_LOGD(TAG, "OnPublishHealth");

    PublishChangedAvailability();
    m_mqttClient.Publish(HealthMessages::StateTopic, HealthMessages::BuildState(m_healthSource.GetHealth()).c_str(), true);
}

void Processor::OnShutdown() noexcept
{
    ESP_LOGI(TAG, "OnShutdown");
}

void Processor::PublishController() noexcept
{
    const auto health = m_healthSource.GetHealth();
    for (const auto& message : HealthMessages::BuildDiscovery(health))
        m_mqttClient.Publish(message.Topic.c_str(), message.Payload.c_str(), false);

    m_mqttClient.Publish(HealthMessages::StateTopic, HealthMessages::BuildState(health).c_str(), true);
}

void Processor::PublishChangedAvailability() noexcept
{
    struct Entry
    {
        std::shared_ptr<IDevice> device;
        bool isAvailable;
    };

    // Copied first: the graph lock must not be taken while holding m_syncRoot
    std::vector<Entry> entries;
    {
        LockGuard guard(m_syncRoot);
        for (const auto& [_, entry] : m_devices)
        {
            if (entry.publishedAvailability)
                entries.push_back({ entry.device, *entry.publishedAvailability });
        }
    }

    m_graph.RunWithGraphLocked([&]
    {
        std::erase_if(entries, [](Entry& entry)
        {
            const bool wasAvailable = entry.isAvailable;
            entry.isAvailable = entry.device->IsAvailable();
            return entry.isAvailable == wasAvailable;
        });
    });

    for (const auto& entry : entries)
        PublishAvailability(*entry.device, entry.isAvailable);
}

void Processor::PublishAvailability(const IDevice& device, bool isAvailable) noexcept
{
    const std::string_view id = device.GetId();
    {
        LockGuard guard(m_syncRoot);
        const auto it = m_devices.find(id);
        if (it == m_devices.end() || it->second.device.get() != &device)
            return; // Replaced or removed meanwhile

        it->second.publishedAvailability = isAvailable;
    }

    m_mqttClient.Publish(Availability::BuildDeviceTopic(id).c_str(), isAvailable ? Availability::Online : Availability::Offline, true);
}

void Processor::PublishDevice(IDevice& device, bool subscribe) noexcept
{
    StateMessageList states;
    bool isAvailable = true;
    m_graph.RunWithGraphLocked([&]
    {
        if (subscribe)
            device.SubscribeToStateChanges();

        device.BuildStateMessages(states);
        isAvailable = device.IsAvailable();
    });

    PublishDeviceDiscovery(device);
    PublishAvailability(device, isAvailable);
    PublishStates(states);
}

void Processor::PublishDeviceDiscovery(const IDevice& device) noexcept
{
    std::string_view id = device.GetId();
    ESP_LOGI(TAG, "PublishDeviceDiscovery (Id: %.*s)", (int)id.length(), id.data());

    char topic[64];
    std::vector<char> payload(IDevice::MaxDiscoveryPayloadSize); // Too large for the stack of this task
    if (!device.BuildDiscoveryTopic(topic, sizeof(topic)) || !device.BuildDiscoveryPayload(payload.data(), payload.size()))
    {
        ESP_LOGW(TAG, "Discovery of %.*s does not fit, not published", (int)id.length(), id.data());
        return;
    }

    m_mqttClient.Publish(topic, payload.data(), false);
}

void Processor::PublishStates(const StateMessageList& states) noexcept
{
    for (size_t i = 0; i < states.Count(); i++)
        m_mqttClient.Publish(states[i].Topic, states[i].Payload, states[i].Retain);
}

void Processor::PublishDeviceRemoval(const IDevice& device) noexcept
{
    std::string_view id = device.GetId();
    ESP_LOGI(TAG, "PublishDeviceRemoval (Id: %.*s)", (int)id.length(), id.data());

    char topic[64];
    device.BuildDiscoveryTopic(topic, sizeof(topic));
    m_mqttClient.Publish(topic, "", true);
    m_mqttClient.Publish(Availability::BuildDeviceTopic(id).c_str(), "", true);
}

std::shared_ptr<IDevice> Processor::TryGetDeviceById(std::string_view id) const noexcept
{
    LockGuard guard(m_syncRoot);
    auto it = m_devices.find(id);
    return it != m_devices.end() ? it->second.device : nullptr;
}
