#include "BridgeEvent.h"

#include <algorithm>

BridgeEvent BridgeEvent::MqttConnected() noexcept
{
    return Create(Type::MqttConnected, {}, {});
}

std::optional<BridgeEvent> BridgeEvent::MqttData(std::string_view topic, std::string_view payload, bool isRetained) noexcept
{
    if (topic.length() > sizeof(m_deviceIdOrTopic) || payload.length() > sizeof(m_payload))
        return std::nullopt;

    return Create(Type::MqttData, topic, payload, isRetained);
}

BridgeEvent BridgeEvent::CompleteDeviceRegistration(std::string_view deviceId) noexcept
{
    return Create(Type::CompleteDeviceRegistration, deviceId, {});
}

BridgeEvent BridgeEvent::UnregisterDevice(std::string_view deviceId) noexcept
{
    return Create(Type::UnregisterDevice, deviceId, {});
}

BridgeEvent BridgeEvent::PublishNextDiscovery() noexcept
{
    return Create(Type::PublishNextDiscovery, {}, {});
}

BridgeEvent BridgeEvent::PublishState(std::string_view deviceId) noexcept
{
    return Create(Type::PublishState, deviceId, {});
}

BridgeEvent BridgeEvent::PublishHealth() noexcept
{
    return Create(Type::PublishHealth, {}, {});
}

BridgeEvent BridgeEvent::Shutdown() noexcept
{
    return Create(Type::Shutdown, {}, {});
}

BridgeEvent::Type BridgeEvent::GetType() const noexcept
{
    return m_type;
}

std::string_view BridgeEvent::GetDeviceId() const noexcept
{
    return std::string_view(m_deviceIdOrTopic, m_deviceIdOrTopicLength);
}

std::string_view BridgeEvent::GetTopic() const noexcept
{
    return std::string_view(m_deviceIdOrTopic, m_deviceIdOrTopicLength);
}

std::string_view BridgeEvent::GetPayload() const noexcept
{
    return std::string_view(m_payload, m_payloadLength);
}

bool BridgeEvent::IsRetained() const noexcept
{
    return m_isRetained;
}

BridgeEvent BridgeEvent::Create(Type type, std::string_view deviceIdOrTopic, std::string_view payload, bool isRetained) noexcept
{
    BridgeEvent event{};
    event.m_type = type;
    event.m_deviceIdOrTopicLength = static_cast<uint8_t>(std::min(deviceIdOrTopic.length(), sizeof(event.m_deviceIdOrTopic)));
    std::copy_n(deviceIdOrTopic.data(), event.m_deviceIdOrTopicLength, event.m_deviceIdOrTopic);
    event.m_payloadLength = static_cast<uint8_t>(std::min(payload.length(), sizeof(event.m_payload)));
    std::copy_n(payload.data(), event.m_payloadLength, event.m_payload);
    event.m_isRetained = isRetained;
    return event;
}
