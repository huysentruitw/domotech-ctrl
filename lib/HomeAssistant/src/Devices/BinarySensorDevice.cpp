#include "BinarySensorDevice.h"

#include <PinFactory.h>

BinarySensorDevice::BinarySensorDevice(std::string_view id, const std::weak_ptr<DigitalPassthroughFilter>& filter, const std::weak_ptr<IEventBus>& eventBus) noexcept
    : Device(id, filter, eventBus)
{
}

bool BinarySensorDevice::BuildDiscoveryTopic(char* buffer, size_t bufferLength) const noexcept
{
    std::string_view id = GetId();
    int required = snprintf(buffer, bufferLength, "homeassistant/binary_sensor/%.*s/config", (int)id.length(), id.data());
    return required >= 0 && static_cast<size_t>(required) < bufferLength;
}

bool BinarySensorDevice::BuildDiscoveryPayload(char* buffer, size_t bufferLength) const noexcept
{
    std::string_view id = GetId();
    std::string_view device = GetJsonDevice();
    int required = snprintf(buffer, bufferLength,
        "{"
        "\"unique_id\": \"%.*s\","
        "\"name\": null,"
        "\"device\": %.*s,"
        "\"availability\": [{\"topic\": \"%s\"},{\"topic\": \"domo/dev/%.*s/availability\"}],"
        "\"availability_mode\": \"all\","
        "\"state_topic\": \"domo/dev/%.*s/state\","
        "\"payload_on\": \"ON\","
        "\"payload_off\": \"OFF\","
        "\"optimistic\": false,"
        "\"retain\": true"
        "}",
        (int)id.length(), id.data(),
        (int)device.length(), device.data(),
        Availability::Topic, (int)id.length(), id.data(),
        (int)id.length(), id.data());

    return required >= 0 && static_cast<size_t>(required) < bufferLength;        
}

bool BinarySensorDevice::BuildStateMessages(StateMessageList& list) const noexcept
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

void BinarySensorDevice::SubscribeToStateChanges() noexcept
{
    if (m_tap)
        return; // Already subscribed

    auto filter = TryGetFilter();
    if (!filter)
        return;

    auto outputPin = filter->GetOutputPin();
    m_tap = PinFactory::CreateInputPin<DigitalValue>(this);
    Pin::Connect(m_tap, outputPin);
}

void BinarySensorDevice::ProcessCommand(std::string_view subtopic, std::string_view command) const noexcept
{
    // This device doesn't support commands
}

void BinarySensorDevice::OnPinStateChanged(const Pin& pin) noexcept
{
    if (!m_tap)
        return;

    EnqueuePublishState();
}
