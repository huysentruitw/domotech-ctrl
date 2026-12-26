#include "BinarySensorDevice.h"

#include <PinFactory.h>

BinarySensorDevice::BinarySensorDevice(std::string_view id, const std::weak_ptr<DigitalPassthroughFilter>& filter, const std::weak_ptr<IEventBus>& eventBus) noexcept
    : Device(id, filter, eventBus)
{
}

std::string BinarySensorDevice::BuildDiscoveryTopic() const noexcept
{
    return BuildDiscoveryTopicFor("binary_sensor");
}

std::string BinarySensorDevice::BuildDiscoveryPayload() const noexcept
{
    return "{"
        + BuildCommonProperties()
        + BuildTopicProperty("state_topic", "state")
        + "\"payload_on\": \"ON\","
          "\"payload_off\": \"OFF\","
          "\"optimistic\": false,"
          "\"retain\": true"
          "}";
}

std::vector<StateMessage> BinarySensorDevice::BuildStateMessages() const noexcept
{
    if (!m_tap)
        return {};

    return {
        { .Topic = BuildTopic("state"), .Payload = m_tap->GetStateAs<DigitalValue>() ? "ON" : "OFF", .Retain = true },
    };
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
