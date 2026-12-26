#include "SwitchDevice.h"

#include <PinFactory.h>

SwitchDevice::SwitchDevice(std::string_view id, const std::weak_ptr<SwitchFilter>& filter, const std::weak_ptr<IEventBus>& eventBus) noexcept
    : Device(id, filter, eventBus)
{
}

std::string SwitchDevice::BuildDiscoveryTopic() const noexcept
{
    return BuildDiscoveryTopicFor("switch");
}

std::string SwitchDevice::BuildDiscoveryPayload() const noexcept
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

std::vector<StateMessage> SwitchDevice::BuildStateMessages() const noexcept
{
    if (!m_tap)
        return {};

    return {
        { .Topic = BuildTopic("state"), .Payload = m_tap->GetStateAs<DigitalValue>() ? "ON" : "OFF", .Retain = true },
    };
}

void SwitchDevice::SubscribeToStateChanges() noexcept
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

void SwitchDevice::ProcessCommand(std::string_view subtopic, std::string_view command) const noexcept
{
    if (subtopic != "switch")
        return;

    const auto state = command == "ON" ? DigitalValue(true) : DigitalValue(false);
    if (auto filter = TryGetFilter())
        filter->SetState(state);
}

void SwitchDevice::OnPinStateChanged(const Pin& pin) noexcept
{
    if (!m_tap)
        return;

    EnqueuePublishState();
}
