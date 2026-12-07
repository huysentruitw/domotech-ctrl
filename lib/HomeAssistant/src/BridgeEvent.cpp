#include "BridgeEvent.h"

#include <algorithm>

BridgeEvent BridgeEvent::MqttConnected() noexcept
{
    return Create(Type::MqttConnected, {}, {});
}

std::optional<BridgeEvent> BridgeEvent::MqttData(std::string_view topic, std::string_view payload) noexcept
{
    if (topic.length() > sizeof(m_key) || payload.length() > sizeof(m_value))
        return std::nullopt;

    return Create(Type::MqttData, topic, payload);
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
    return std::string_view(m_key, m_keyLength);
}

std::string_view BridgeEvent::GetTopic() const noexcept
{
    return std::string_view(m_key, m_keyLength);
}

std::string_view BridgeEvent::GetPayload() const noexcept
{
    return std::string_view(m_value, m_valueLength);
}

BridgeEvent BridgeEvent::Create(Type type, std::string_view key, std::string_view value) noexcept
{
    BridgeEvent event{};
    event.m_type = type;
    event.m_keyLength = static_cast<uint8_t>(std::min(key.length(), sizeof(event.m_key)));
    std::copy_n(key.data(), event.m_keyLength, event.m_key);
    event.m_valueLength = static_cast<uint8_t>(std::min(value.length(), sizeof(event.m_value)));
    std::copy_n(value.data(), event.m_valueLength, event.m_value);
    return event;
}
