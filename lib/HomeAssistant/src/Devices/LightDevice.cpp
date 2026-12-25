#include "LightDevice.h"

#include <PinFactory.h>

LightDevice::LightDevice(std::string_view id, const std::weak_ptr<LightFilter>& filter, const std::weak_ptr<IEventBus>& eventBus) noexcept
    : Device(id, filter, eventBus)
{
}

bool LightDevice::BuildDiscoveryTopic(char* buffer, size_t bufferLength) const noexcept
{
    std::string_view id = GetId();
    int required = snprintf(buffer, bufferLength, "homeassistant/light/%.*s/config", (int)id.length(), id.data());
    return required >= 0 && static_cast<size_t>(required) < bufferLength;
}

bool LightDevice::BuildDiscoveryPayload(char* buffer, size_t bufferLength) const noexcept
{
    std::string_view id = GetId();
    std::string_view device = GetJsonDevice();
    int required = snprintf(buffer, bufferLength,
        "{"
        "\"unique_id\": \"%.*s\","
        "\"name\": null,"
        "\"device\": %.*s,"
        "%s,"
        "\"state_topic\": \"domo/dev/%.*s/state\","
        "\"command_topic\": \"domo/dev/%.*s/switch\","
        "\"payload_on\": \"ON\","
        "\"payload_off\": \"OFF\","
        "\"optimistic\": false,"
        "\"retain\": false"
        "}",
        (int)id.length(), id.data(),
        (int)device.length(), device.data(),
        GetJsonAvailability(),
        (int)id.length(), id.data(),
        (int)id.length(), id.data());

    return required >= 0 && static_cast<size_t>(required) < bufferLength;
}

bool LightDevice::BuildStateMessages(StateMessageList& list) const noexcept
{
    if (!m_tap)
        return false;

    std::string_view id = GetId();

    StateMessage message{};
    snprintf(message.Topic, sizeof(message.Topic), "domo/dev/%.*s/state", (int)id.length(), id.data());
    snprintf(message.Payload, sizeof(message.Payload), m_tap->GetStateAs<DigitalValue>() ? "ON" : "OFF");
    message.Retain = true;
    return list.Add(message);
}

bool LightDevice::IsAvailable() const noexcept
{
    const auto filter = TryGetFilter();
    return filter && IsReachable(filter->GetControlOutputPin());
}

void LightDevice::SubscribeToStateChanges() noexcept
{
    if (m_tap)
        return; // Already subscribed

    auto filter = TryGetFilter();
    if (!filter)
        return;

    auto controlPin = filter->GetControlOutputPin();
    m_tap = PinFactory::CreateInputPin<DigitalValue>(this);
    Pin::Connect(m_tap, controlPin);
}

void LightDevice::ProcessCommand(std::string_view subtopic, std::string_view command) const noexcept
{
    if (subtopic != "switch")
        return;

    const auto state = command == "ON" ? DigitalValue(true) : DigitalValue(false);
    if (auto filter = TryGetFilter())
        filter->SetState(state);
}

void LightDevice::OnPinStateChanged(const Pin& pin) noexcept
{
    if (!m_tap)
        return;

    EnqueuePublishState();
}
