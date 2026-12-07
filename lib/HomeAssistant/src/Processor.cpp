#include "Processor.h"

#include <LockGuard.h>

#include <cstring>

#ifndef NATIVE_BUILD
    #include "esp_log.h"
#else
    #define ESP_LOGI(...) {}
    #define ESP_LOGW(...) {}
#endif

#define TAG "HA_PROC"

namespace
{
    // Holds the (optional) lock that guards the filter/pin graph
    class GraphLockGuard final
    {
    public:
        explicit GraphLockGuard(const Lock* lock) noexcept : m_lock(lock) { if (m_lock) m_lock->Take(); }
        ~GraphLockGuard() noexcept { if (m_lock) m_lock->Release(); }

    private:
        const Lock* const m_lock;
    };
}

Processor::Processor(IMqttClient& client, IEventBus& eventBus, const Lock* graphLock) noexcept
    : m_syncRoot()
    , m_graphLock(graphLock)
    , m_mqttClient(client)
    , m_eventBus(eventBus)
{
}

void Processor::RegisterDevice(const std::shared_ptr<IDevice>& device) noexcept
{
    const std::string_view id = device->GetId();
    ESP_LOGI(TAG, "RegisterDevice (Id: %.*s)", (int)id.length(), id.data());

    // Already add the device to the map, so we don't have to pass the pointer over the FreeRTOS queue
    {
        LockGuard guard(m_syncRoot);
        m_devices.emplace(id, device);
    }

    BridgeEvent event{};
    event.Type = BridgeEvent::Type::CompleteDeviceRegistration;
    event.IdLength = std::min(id.length(), (size_t)sizeof(event.Id));
    memcpy(event.Id, id.data(), event.IdLength);
    if (!m_eventBus.EnqueueEvent(event))
        ESP_LOGW(TAG, "Registration of %.*s postponed until the next MQTT connect", (int)id.length(), id.data());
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
        while (!m_discoveryQueue.empty())
            m_discoveryQueue.pop();

        if (m_devices.empty())
            return;

        for (auto& [id, _] : m_devices)
            m_discoveryQueue.emplace(id);
    }

    BridgeEvent event{};
    event.Type = BridgeEvent::Type::PublishNextDiscovery;
    if (!m_eventBus.EnqueueEvent(event))
        OnPublishNextDiscovery(); // Queue full: publish inline rather than never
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

    // Commands change filter and pin state, which the process task also does
    GraphLockGuard guard(m_graphLock);
    if (auto device = TryGetDeviceById(id))
        device->ProcessCommand(subtopic, payload);
}

void Processor::OnCompleteDeviceRegistration(const BridgeEvent& event) noexcept
{
    std::string_view id(event.Id, event.IdLength);
    ESP_LOGI(TAG, "OnCompleteDeviceRegistration (Id: %.*s)", (int)id.length(), id.data());
    PublishDevice(id);
}

void Processor::OnUnregisterDevice(const BridgeEvent& event) noexcept
{
    std::string_view id(event.Id, event.IdLength);
    ESP_LOGI(TAG, "OnUnregisterDevice (Id: %.*s)", (int)id.length(), id.data());

    // Destroying a device detaches its tap pins from the filter: do it under the graph lock
    GraphLockGuard graphGuard(m_graphLock);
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
    ESP_LOGI(TAG, "OnPublishNextDiscovery");

    while (true)
    {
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

        PublishDevice(id);

        if (!hasMore)
            return;

        // Publish one device per event so other events get handled in between.
        // We run on the event task, so this never blocks; if the queue is full, continue inline.
        BridgeEvent event{};
        event.Type = BridgeEvent::Type::PublishNextDiscovery;
        if (m_eventBus.EnqueueEvent(event))
            return;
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

void Processor::PublishDevice(std::string_view id) noexcept
{
    ESP_LOGI(TAG, "PublishDevice (Id: %.*s)", (int)id.length(), id.data());

    char topic[64];
    char payload[640];
    StateMessageList states;

    {
        // Subscribing connects pins and building states reads them: hold the graph lock, and
        // drop our device reference before releasing it so the device is never destroyed outside it
        GraphLockGuard guard(m_graphLock);
        auto device = TryGetDeviceById(id);
        if (!device)
            return;

        // Idempotent; also covers a device whose CompleteDeviceRegistration event was dropped
        device->SubscribeToStateChanges();

        if (!device->BuildDiscoveryTopic(topic, sizeof(topic)) || !device->BuildDiscoveryPayload(payload, sizeof(payload)))
        {
            ESP_LOGW(TAG, "Discovery for %.*s does not fit", (int)id.length(), id.data());
            return;
        }

        device->BuildStateMessages(states);
    }

    // Publish without holding the graph lock
    m_mqttClient.Publish(topic, payload, false);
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
}

std::shared_ptr<IDevice> Processor::TryGetDeviceById(std::string_view id) const noexcept
{
    LockGuard guard(m_syncRoot);
    auto it = m_devices.find(id);
    return it != m_devices.end() ? it->second : nullptr;
}
