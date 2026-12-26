#include "TemperatureSensorDevice.h"
#include "FormatTemperature.h"

#include <PinFactory.h>

TemperatureSensorDevice::TemperatureSensorDevice(std::string_view id, const std::weak_ptr<TemperatureSensorFilter>& filter, const std::weak_ptr<IEventBus>& eventBus) noexcept
    : Device(id, filter, eventBus)
{
}

std::string TemperatureSensorDevice::BuildDiscoveryTopic() const noexcept
{
    return BuildDiscoveryTopicFor("sensor");
}

std::string TemperatureSensorDevice::BuildDiscoveryPayload() const noexcept
{
    return "{"
        + BuildCommonProperties()
        + BuildTopicProperty("state_topic", "state")
        + "\"device_class\": \"temperature\","
          "\"unit_of_measurement\": \"°C\","
          "\"state_class\": \"measurement\","
          "\"suggested_display_precision\": 1"
          "}";
}

std::vector<StateMessage> TemperatureSensorDevice::BuildStateMessages() const noexcept
{
    const auto filter = TryGetFilter();
    if (!filter)
        return {};

    return {
        { .Topic = BuildTopic("state"), .Payload = FormatTemperature(filter->GetTemperature()), .Retain = true },
    };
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
