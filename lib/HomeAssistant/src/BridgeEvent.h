#pragma once

#include <cstdint>
#include <optional>
#include <string_view>
#include <type_traits>

class BridgeEvent final
{
public:
    enum class Type : uint8_t {
        MqttConnected,
        MqttData,
        CompleteDeviceRegistration,
        UnregisterDevice,
        PublishNextDiscovery,
        PublishState,
        Shutdown,
    };

    BridgeEvent() noexcept = default;

    static BridgeEvent MqttConnected() noexcept;
    static std::optional<BridgeEvent> MqttData(std::string_view topic, std::string_view payload, bool isRetained = false) noexcept;
    static BridgeEvent CompleteDeviceRegistration(std::string_view deviceId) noexcept;
    static BridgeEvent UnregisterDevice(std::string_view deviceId) noexcept;
    static BridgeEvent PublishNextDiscovery() noexcept;
    static BridgeEvent PublishState(std::string_view deviceId) noexcept;
    static BridgeEvent Shutdown() noexcept;

    Type GetType() const noexcept;
    std::string_view GetDeviceId() const noexcept;
    std::string_view GetTopic() const noexcept;
    std::string_view GetPayload() const noexcept;
    bool IsRetained() const noexcept; // Stored by the broker, so possibly old; it is sent on every (re)subscribe

    bool operator==(const BridgeEvent& other) const noexcept
    {
        return m_type == other.m_type && GetDeviceId() == other.GetDeviceId() && GetPayload() == other.GetPayload();
    }

private:
    Type m_type;
    uint8_t m_deviceIdOrTopicLength;
    uint8_t m_payloadLength;
    bool m_isRetained;
    char m_deviceIdOrTopic[64];
    char m_payload[16];

    static BridgeEvent Create(Type type, std::string_view deviceIdOrTopic, std::string_view payload, bool isRetained = false) noexcept;
};

static_assert(std::is_trivially_copyable_v<BridgeEvent>);
