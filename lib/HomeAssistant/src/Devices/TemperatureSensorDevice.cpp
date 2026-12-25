#include "TemperatureSensorDevice.h"

#include <PinFactory.h>

#include <cstdio>

TemperatureSensorDevice::TemperatureSensorDevice(std::string_view id, const std::weak_ptr<TemperatureSensorFilter>& filter, const std::weak_ptr<IEventBus>& eventBus) noexcept
    : Device(id, filter, eventBus)
{
}

bool TemperatureSensorDevice::BuildDiscoveryTopic(char* buffer, size_t bufferLength) const noexcept
{
    std::string_view id = GetId();
    int required = snprintf(buffer, bufferLength, "homeassistant/sensor/%.*s/config", (int)id.length(), id.data());
    return required >= 0 && static_cast<size_t>(required) < bufferLength;
}

bool TemperatureSensorDevice::BuildDiscoveryPayload(char* buffer, size_t bufferLength) const noexcept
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
        "\"device_class\": \"temperature\","
        "\"unit_of_measurement\": \"°C\","
        "\"state_class\": \"measurement\","
        "\"suggested_display_precision\": 1"
        "}",
        (int)id.length(), id.data(),
        (int)device.length(), device.data(),
        GetJsonAvailability(),
        (int)id.length(), id.data());

    return required >= 0 && static_cast<size_t>(required) < bufferLength;
}

bool TemperatureSensorDevice::BuildStateMessages(StateMessageList& list) const noexcept
{
    auto filter = TryGetFilter();
    if (!filter)
        return false;

    std::string_view id = GetId();

    StateMessage message{};
    snprintf(message.Topic, sizeof(message.Topic), "domo/dev/%.*s/state", (int)id.length(), id.data());

    if (const auto temperature = filter->GetTemperature())
        snprintf(message.Payload, sizeof(message.Payload), "%.1f", *temperature);
    else
        snprintf(message.Payload, sizeof(message.Payload), "None");

    message.Retain = true;
    return list.Add(message);
}

bool TemperatureSensorDevice::IsAvailable() const noexcept
{
    const auto filter = TryGetFilter();
    return filter && IsReachable(filter->GetTemperatureInputPin());
}

void TemperatureSensorDevice::SubscribeToStateChanges() noexcept
{
    if (m_tap)
        return;

    auto filter = TryGetFilter();
    if (!filter)
        return;

    m_tap = PinFactory::CreateInputPin<DigitalValue>(this);
    Pin::Connect(m_tap, filter->GetStateChangedPin());
}

void TemperatureSensorDevice::ProcessCommand(std::string_view, std::string_view) const noexcept
{
}

void TemperatureSensorDevice::OnPinStateChanged(const Pin&) noexcept
{
    if (m_tap)
        EnqueuePublishState();
}
