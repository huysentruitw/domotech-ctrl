#include "Processor.h"

#include <LockGuard.h>

#include <cstring>

#ifndef NATIVE_BUILD
    #include "esp_log.h"
#else
    #define ESP_LOGI(...) {}
#endif

#define TAG "HA_PROC"

namespace
{
    // Every device announces itself on "homeassistant/<component>/<id>/config"; returns the <id>
    // part, or an empty view if the topic doesn't have that shape.
    std::string_view DeviceIdFromDiscoveryTopic(std::string_view topic) noexcept
    {
        const size_t componentStart = topic.find('/') + 1;
        if (componentStart == 0)
            return {};

        const size_t idStart = topic.find('/', componentStart) + 1;
        const size_t idEnd = topic.rfind('/');
        if (idStart == 0 || idEnd == std::string_view::npos || idEnd <= idStart)
            return {};

        return topic.substr(idStart, idEnd - idStart);
    }
}

Processor::Processor(IMqttClient& client, IEventBus& eventBus) noexcept
    : m_syncRoot()
    , m_mqttClient(client)
    , m_eventBus(eventBus)
{
}

void Processor::RegisterDevice(const std::shared_ptr<IDevice>& device) noexcept
{
    const std::string_view id = device->GetId();
    ESP_LOGI(TAG, "RegisterDevice (Id: %.*s)", (int)id.length(), id.data());

    // Already add the device to the map, so we don't have to pass the pointer over the FreeRTOS queue.
    // Replace any device registered under the same id: it belongs to a filter that no longer exists.
    {
        LockGuard guard(m_syncRoot);
        m_devices.insert_or_assign(std::string(id), device);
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

    // Remove the device right away (not when the event is processed): a device registered again
    // under the same id before the event is handled must not be removed. The event only carries
    // the discovery topic, so HA can be told the device is gone.
    std::shared_ptr<IDevice> device;
    {
        LockGuard guard(m_syncRoot);
        const auto it = m_devices.find(id);
        if (it == m_devices.end())
            return;

        device = std::move(it->second);
        m_devices.erase(it);
    }

    if (!device->BuildDiscoveryTopic(event.Topic, sizeof(event.Topic)))
        return;

    event.TopicLength = strlen(event.Topic);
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
        while (!m_discoveryQueue.empty())
            m_discoveryQueue.pop();

        if (m_devices.empty())
            return;

        for (auto& [id, _] : m_devices)
            m_discoveryQueue.emplace(id);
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
        
    if (auto device = TryGetDeviceById(id))
        device->ProcessCommand(subtopic, payload);
}

void Processor::OnCompleteDeviceRegistration(const BridgeEvent& event) noexcept
{
    std::string_view id(event.Id, event.IdLength);
    ESP_LOGI(TAG, "OnCompleteDeviceRegistration (Id: %.*s)", (int)id.length(), id.data());
    if (auto device = TryGetDeviceById(id))
    {
        device->SubscribeToStateChanges();
        PublishDeviceDiscovery(*device);
        PublishDeviceState(*device);
    }
}

void Processor::OnUnregisterDevice(const BridgeEvent& event) noexcept
{
    std::string_view topic(event.Topic, event.TopicLength);
    ESP_LOGI(TAG, "OnUnregisterDevice (Topic: %.*s)", (int)topic.length(), topic.data());

    // The device was already removed by UnregisterDevice. If a device registered since (same id
    // after a rescan) announces itself on the same discovery topic, don't clear that topic: its
    // CompleteDeviceRegistration (queued behind this event) or a discovery run then updates the
    // HA entity in place, instead of HA deleting the entity and creating it again.
    if (IsDiscoveryTopicInUse(topic))
        return;

    PublishDeviceRemoval(event.Topic);
}

void Processor::OnPublishNextDiscovery() noexcept
{
    ESP_LOGI(TAG, "OnPublishNextDiscovery");

    bool hasMore;
    std::string id;

    {
        LockGuard guard(m_syncRoot);
        if (m_discoveryQueue.empty())
            return;

        id = m_discoveryQueue.front();
        m_discoveryQueue.pop();

        hasMore = !m_discoveryQueue.empty();
    }

    if (auto device = TryGetDeviceById(id))
    {
        PublishDeviceDiscovery(*device);
        PublishDeviceState(*device);
    }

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

void Processor::PublishDeviceRemoval(const char* discoveryTopic) noexcept
{
    ESP_LOGI(TAG, "PublishDeviceRemoval (Topic: %s)", discoveryTopic);

    // An empty discovery config tells HA to remove the entity
    m_mqttClient.Publish(discoveryTopic, "", true);
}

void Processor::PublishDeviceState(const IDevice& device) noexcept
{
    std::string_view id = device.GetId();
    ESP_LOGI(TAG, "PublishDeviceState (Id: %.*s)", (int)id.length(), id.data());

    StateMessageList list;
    device.BuildStateMessages(list);
    for (size_t i = 0; i < list.Count(); i++)
        m_mqttClient.Publish(list[i].Topic, list[i].Payload, list[i].Retain);
}

bool Processor::IsDiscoveryTopicInUse(std::string_view topic) const noexcept
{
    // Device ids are unique and part of the topic, so only the device with that id can announce
    // on it: one lookup instead of building every device's topic (a rescan unregisters them all).
    // A topic we can't parse falls back to clearing it, which HA recovers from.
    const auto device = TryGetDeviceById(DeviceIdFromDiscoveryTopic(topic));
    if (!device)
        return false;

    char currentTopic[sizeof(BridgeEvent::Topic)];
    return device->BuildDiscoveryTopic(currentTopic, sizeof(currentTopic)) && topic == currentTopic;
}

std::shared_ptr<IDevice> Processor::TryGetDeviceById(std::string_view id) const noexcept
{
    LockGuard guard(m_syncRoot);
    auto it = m_devices.find(id);
    return it != m_devices.end() ? it->second : nullptr;
}
