#include "MqttStatus.h"

#include <cstdio>

void MqttStatus::OnStarted(uint32_t now) noexcept
{
    m_since = now;
    m_lastError = MqttError::None;
    m_state = MqttState::Connecting;
}

void MqttStatus::OnConnected(uint32_t now) noexcept
{
    m_since = now;
    m_lastError = MqttError::None;
    m_state = MqttState::Connected;
}

void MqttStatus::OnDisconnected(uint32_t now) noexcept
{
    // A failed retry is reported as a disconnect too; keep counting from when the connection was lost
    if (m_state != MqttState::Connected)
        return;

    m_since = now;
    m_state = MqttState::Disconnected;
}

void MqttStatus::OnError(MqttError error) noexcept
{
    m_lastError = error;
}

void MqttStatus::OnConnectionRefused(uint8_t returnCode) noexcept
{
    switch (returnCode)
    {
        case 1:  OnError(MqttError::RefusedProtocol);          break;
        case 2:  OnError(MqttError::RefusedClientId);          break;
        case 3:  OnError(MqttError::RefusedServerUnavailable); break;
        case 4:  OnError(MqttError::RefusedBadCredentials);    break;
        case 5:  OnError(MqttError::RefusedNotAuthorized);     break;
        default: OnError(MqttError::Refused);                  break;
    }
}

size_t MqttStatus::Describe(uint32_t now, char* out, size_t size) const noexcept
{
    if (size == 0)
        return 0;

    const MqttState state = m_state;
    const MqttError error = m_lastError;

    const char* text;
    switch (state)
    {
        case MqttState::NotStarted:   text = "not started";  break;
        case MqttState::Connecting:   text = "connecting";   break;
        case MqttState::Connected:    text = "connected";    break;
        case MqttState::Disconnected: text = "disconnected"; break;
        default:                      text = "unknown";      break;
    }

    int length = snprintf(out, size, "%s", text);

    if (state != MqttState::NotStarted && length >= 0 && (size_t)length < size)
    {
        const uint32_t since = m_since;
        char duration[16];
        FormatDuration(now >= since ? now - since : 0, duration, sizeof(duration));
        length += snprintf(out + length, size - length, " for %s", duration);
    }

    if (error != MqttError::None && length >= 0 && (size_t)length < size)
        length += snprintf(out + length, size - length, " (%s)", ToString(error));

    if (length < 0)
        return 0;

    return (size_t)length < size ? (size_t)length : size - 1;
}

const char* MqttStatus::ToString(MqttError error) noexcept
{
    switch (error)
    {
        case MqttError::None:                     return "no error";
        case MqttError::HostNotFound:             return "broker host not found";
        case MqttError::ConnectionFailed:         return "broker unreachable or refusing connections";
        case MqttError::Timeout:                  return "connection timed out";
        case MqttError::Network:                  return "network error";
        case MqttError::RefusedProtocol:          return "broker refused the protocol version";
        case MqttError::RefusedClientId:          return "broker rejected the client id";
        case MqttError::RefusedServerUnavailable: return "broker unavailable";
        case MqttError::RefusedBadCredentials:    return "bad username or password";
        case MqttError::RefusedNotAuthorized:     return "not authorized";
        case MqttError::Refused:                  return "connection refused";
        default:                                  return "unknown error";
    }
}

size_t MqttStatus::FormatDuration(uint32_t seconds, char* out, size_t size) noexcept
{
    constexpr uint32_t Minute = 60, Hour = 60 * Minute, Day = 24 * Hour;

    int length;
    if (seconds < Minute)
        length = snprintf(out, size, "%us", (unsigned)seconds);
    else if (seconds < Hour)
        length = snprintf(out, size, "%um %us", (unsigned)(seconds / Minute), (unsigned)(seconds % Minute));
    else if (seconds < Day)
        length = snprintf(out, size, "%uh %um", (unsigned)(seconds / Hour), (unsigned)(seconds % Hour / Minute));
    else
        length = snprintf(out, size, "%ud %uh", (unsigned)(seconds / Day), (unsigned)(seconds % Day / Hour));

    if (length < 0 || size == 0)
        return 0;

    return (size_t)length < size ? (size_t)length : size - 1;
}
