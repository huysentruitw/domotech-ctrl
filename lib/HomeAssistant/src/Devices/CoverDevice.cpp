#include "CoverDevice.h"

#include <PinFactory.h>

#include <charconv>

CoverDevice::CoverDevice(std::string_view id, const std::weak_ptr<ShutterFilter>& filter, const std::weak_ptr<IEventBus>& eventBus) noexcept
    : Device(id, filter, eventBus)
{
}

bool CoverDevice::BuildDiscoveryTopic(char* buffer, size_t bufferLength) const noexcept
{
    std::string_view id = GetId();
    int required = snprintf(buffer, bufferLength, "homeassistant/cover/%.*s/config", (int)id.length(), id.data());
    return required >= 0 && static_cast<size_t>(required) < bufferLength;
}

bool CoverDevice::BuildDiscoveryPayload(char* buffer, size_t bufferLength) const noexcept
{
    std::string_view id = GetId();
    std::string_view device = GetJsonDevice();

    const auto filter = TryGetFilter();
    const bool supportsPosition = filter && filter->SupportsPosition();

    char position[256] = "";
    if (supportsPosition)
    {
        snprintf(position, sizeof(position),
            "\"position_topic\": \"domo/dev/%.*s/position\","
            "\"set_position_topic\": \"domo/dev/%.*s/position/set\",",
            (int)id.length(), id.data(),
            (int)id.length(), id.data());
    }

    int required = snprintf(buffer, bufferLength,
        "{"
        "\"unique_id\": \"%.*s\","
        "\"name\": null,"
        "\"device\": %.*s,"
        "%s,"
        "\"state_topic\": \"domo/dev/%.*s/state\","
        "\"command_topic\": \"domo/dev/%.*s/action\","
        "\"payload_open\": \"OPEN\","
        "\"payload_close\": \"CLOSE\","
        "\"payload_stop\": \"STOP\","
        "\"state_opening\": \"OPENING\","
        "\"state_closing\": \"CLOSING\","
        "\"state_stopped\": \"STOPPED\","
        "%s"
        "\"optimistic\": %s,"
        "\"retain\": false"
        "}",
        (int)id.length(), id.data(),
        (int)device.length(), device.data(),
        GetJsonAvailability(),
        (int)id.length(), id.data(),
        (int)id.length(), id.data(),
        position,
        supportsPosition ? "false" : "true"); // Without a position, Home Assistant can only assume that it is open or closed

    return required >= 0 && static_cast<size_t>(required) < bufferLength;
}

bool CoverDevice::BuildStateMessages(StateMessageList& list) const noexcept
{
    if (!m_tapOpen || !m_tapClose)
        return false;

    std::string_view id = GetId();
    const char* payload = m_tapOpen->GetStateAs<DigitalValue>()
        ? "OPENING"
        : m_tapClose->GetStateAs<DigitalValue>()
            ? "CLOSING"
            : "STOPPED";

    StateMessage message{};
    message.Retain = false;

    // Before the state: on STOPPED, Home Assistant takes the last position to tell whether the shutter is open or closed
    const auto filter = TryGetFilter();
    if (const auto position = filter ? filter->GetPosition() : std::nullopt)
    {
        snprintf(message.Topic, sizeof(message.Topic), "domo/dev/%.*s/position", (int)id.size(), id.data());
        snprintf(message.Payload, sizeof(message.Payload), "%u", (unsigned)*position);
        if (!list.Add(message))
            return false;
    }

    snprintf(message.Topic, sizeof(message.Topic), "domo/dev/%.*s/state", (int)id.size(), id.data());
    snprintf(message.Payload, sizeof(message.Payload), "%s", payload);
    return list.Add(message);
}

bool CoverDevice::IsAvailable() const noexcept
{
    const auto filter = TryGetFilter();
    return filter && IsReachable(filter->GetOpenOutputPin()) && IsReachable(filter->GetCloseOutputPin());
}

void CoverDevice::SubscribeToStateChanges() noexcept
{
    if (m_tapOpen && m_tapClose)
        return; // Already subscribed

    auto filter = TryGetFilter();
    if (!filter)
        return;

    auto openPin = filter->GetOpenOutputPin(),
         closePin = filter->GetCloseOutputPin();

    m_tapOpen = PinFactory::CreateInputPin<DigitalValue>(this);
    m_tapClose = PinFactory::CreateInputPin<DigitalValue>(this);
    Pin::Connect(m_tapOpen, openPin);
    Pin::Connect(m_tapClose, closePin);
}

void CoverDevice::ProcessCommand(std::string_view subtopic, std::string_view command) const noexcept
{
    auto filter = TryGetFilter();
    if (!filter)
        return;

    if (subtopic == "position/set")
    {
        if (const auto percentage = ParsePercentage(command))
            filter->SetPosition(*percentage);
    }
    else if (subtopic == "action")
    {
        if (command == "OPEN")
            filter->Open();
        else if (command == "CLOSE")
            filter->Close();
        else
            filter->Stop();
    }
}

std::optional<uint8_t> CoverDevice::ParsePercentage(std::string_view value) noexcept
{
    uint8_t percentage = 0;
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), percentage);
    if (error != std::errc() || end != value.data() + value.size() || percentage > 100)
        return std::nullopt;

    return percentage;
}

void CoverDevice::OnPinStateChanged(const Pin& pin) noexcept
{
    if (!m_tapOpen || !m_tapClose)
        return;

    EnqueuePublishState();
}
