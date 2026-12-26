#include "DimmableLightDevice.h"

#include <PinFactory.h>

DimmableLightDevice::DimmableLightDevice(std::string_view id, const std::weak_ptr<DimmerFilter>& filter, const std::weak_ptr<IEventBus>& eventBus) noexcept
    : Device(id, filter, eventBus)
{
}

std::string DimmableLightDevice::BuildDiscoveryTopic() const noexcept
{
    return BuildDiscoveryTopicFor("light");
}

std::string DimmableLightDevice::BuildDiscoveryPayload() const noexcept
{
    return "{"
        + BuildCommonProperties()
        + BuildTopicProperty("state_topic", "state")
        + BuildTopicProperty("command_topic", "switch")
        + "\"brightness_scale\": 100,"
        + BuildTopicProperty("brightness_state_topic", "brightness")
        + BuildTopicProperty("brightness_command_topic", "brightness/set")
        + "\"payload_on\": \"ON\","
          "\"payload_off\": \"OFF\","
          "\"optimistic\": false,"
          "\"retain\": false"
          "}";
}

std::vector<StateMessage> DimmableLightDevice::BuildStateMessages() const noexcept
{
    if (!m_tap)
        return {};

    const auto percentage = m_tap->GetStateAs<DimmerControlValue>().GetPercentage();

    std::vector<StateMessage> messages;
    messages.push_back({ .Topic = BuildTopic("state"), .Payload = percentage > 0 ? "ON" : "OFF", .Retain = true });

    if (percentage > 0)
        messages.push_back({ .Topic = BuildTopic("brightness"), .Payload = std::to_string(percentage) });

    return messages;
}

void DimmableLightDevice::SubscribeToStateChanges() noexcept
{
    if (m_tap)
        return; // Already subscribed

    auto filter = TryGetFilter();
    if (!filter)
        return;

    auto controlPin = filter->GetControlOutputPin();
    m_tap = PinFactory::CreateInputPin<DimmerControlValue>(this);
    Pin::Connect(m_tap, controlPin);
}

void DimmableLightDevice::ProcessCommand(std::string_view subtopic, std::string_view command) const noexcept
{
    if (subtopic == "switch")
    {
        if (auto filter = TryGetFilter())
            filter->SetState(command == "OFF" ? DimmerControlValue(0) : DimmerControlValue(filter->GetLastOnPercentage(), 2));
    }
    else if (subtopic == "brightness/set")
    {
        if (auto filter = TryGetFilter())
            filter->SetState(DimmerControlValue(ParsePercentage(command), 1));
    }
}

void DimmableLightDevice::OnPinStateChanged(const Pin& pin) noexcept
{
    if (!m_tap)
        return;

    EnqueuePublishState();
}

uint8_t DimmableLightDevice::ParsePercentage(std::string_view value) noexcept
{
    uint32_t result = 0;

    for (char c : value)
    {
        if (c < '0' || c > '9')
            return 0;
        
        result = result * 10 + (c - '0');

        if (result > 100)
            return 100;
    }

    return result;
}
