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
    static std::optional<BridgeEvent> MqttData(std::string_view topic, std::string_view payload) noexcept;
    static BridgeEvent CompleteDeviceRegistration(std::string_view deviceId) noexcept;
    static BridgeEvent UnregisterDevice(std::string_view deviceId) noexcept;
    static BridgeEvent PublishNextDiscovery() noexcept;
    static BridgeEvent PublishState(std::string_view deviceId) noexcept;
    static BridgeEvent Shutdown() noexcept;

    Type GetType() const noexcept;
    std::string_view GetDeviceId() const noexcept;
    std::string_view GetTopic() const noexcept;
    std::string_view GetPayload() const noexcept;

private:
    Type m_type;
    uint8_t m_keyLength;
    uint8_t m_valueLength;
    char m_key[64];
    char m_value[16];

    static BridgeEvent Create(Type type, std::string_view key, std::string_view value) noexcept;
};

static_assert(std::is_trivially_copyable_v<BridgeEvent>);
