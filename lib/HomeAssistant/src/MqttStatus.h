#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

enum class MqttState : uint8_t
{
    NotStarted,
    Connecting,   // Started, never connected yet
    Connected,
    Disconnected, // Was connected, lost it; the client keeps retrying
};

enum class MqttError : uint8_t
{
    None,
    HostNotFound,
    ConnectionFailed,
    Timeout,
    Network,
    RefusedProtocol,
    RefusedClientId,
    RefusedServerUnavailable,
    RefusedBadCredentials,
    RefusedNotAuthorized,
    Refused,
};

// The state of the connection to the MQTT broker, for showing to a person.
// Written by the MQTT task, read from any other task. Times are seconds on a monotonic clock.
class MqttStatus final
{
public:
    void OnStarted(uint32_t now) noexcept;
    void OnConnected(uint32_t now) noexcept;
    void OnDisconnected(uint32_t now) noexcept; // Also reported after each failed attempt
    void OnError(MqttError error) noexcept;
    void OnConnectionRefused(uint8_t returnCode) noexcept; // The MQTT 3.1.1 CONNACK return code

    MqttState GetState() const noexcept { return m_state; }
    MqttError GetLastError() const noexcept { return m_lastError; }

    // Writes e.g. "connected for 2h 5m" or "disconnected for 12s (bad username or password)"
    // and returns its length, truncated to fit `size` including the terminating NUL.
    size_t Describe(uint32_t now, char* out, size_t size) const noexcept;

    static const char* ToString(MqttError error) noexcept;

    // Writes e.g. "45s", "12m 5s", "3h 12m" or "2d 4h"
    static size_t FormatDuration(uint32_t seconds, char* out, size_t size) noexcept;

private:
    std::atomic<MqttState> m_state = MqttState::NotStarted;
    std::atomic<MqttError> m_lastError = MqttError::None;
    std::atomic<uint32_t> m_since = 0; // When the state was entered
};
