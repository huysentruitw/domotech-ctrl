#include "LightDevice.h"

#include <PinFactory.h>

LightDevice::LightDevice(std::string_view id, const std::weak_ptr<LightFilter>& filter, const std::weak_ptr<IEventBus>& eventBus) noexcept
    : Device(id, filter, eventBus)
{
}

std::string LightDevice::BuildDiscoveryTopic() const noexcept
{
    return BuildDiscoveryTopicFor("light");
}

std::string LightDevice::BuildDiscoveryPayload() const noexcept
{
    return "{"
        + BuildCommonProperties()
        + BuildTopicProperty("state_topic", "state")
        + BuildTopicProperty("command_topic", "switch")
        + "\"payload_on\": \"ON\","
          "\"payload_off\": \"OFF\","
          "\"optimistic\": false,"
          "\"retain\": false"
          "}";
}

std::vector<StateMessage> LightDevice::BuildStateMessages() const noexcept
{
    if (!m_tap)
        return {};

    return {
        { .Topic = BuildTopic("state"), .Payload = m_tap->GetStateAs<DigitalValue>() ? "ON" : "OFF", .Retain = true },
    };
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
