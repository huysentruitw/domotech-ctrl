#include "CoverDevice.h"

#include <PinFactory.h>

#include <charconv>

CoverDevice::CoverDevice(std::string_view id, const std::weak_ptr<ShutterFilter>& filter, const std::weak_ptr<IEventBus>& eventBus) noexcept
    : Device(id, filter, eventBus)
{
}

std::string CoverDevice::BuildDiscoveryTopic() const noexcept
{
    return BuildDiscoveryTopicFor("cover");
}

std::string CoverDevice::BuildDiscoveryPayload() const noexcept
{
    const auto filter = TryGetFilter();
    const bool supportsPosition = filter && filter->SupportsPosition();

    std::string position;
    if (supportsPosition)
        position = BuildTopicProperty("position_topic", "position") + BuildTopicProperty("set_position_topic", "position/set");

    // Without a position, Home Assistant can only assume that it is open or closed
    const std::string optimistic = supportsPosition ? "false" : "true";

    return "{"
        + BuildCommonProperties()
        + BuildTopicProperty("state_topic", "state")
        + BuildTopicProperty("command_topic", "action")
        + "\"payload_open\": \"OPEN\","
          "\"payload_close\": \"CLOSE\","
          "\"payload_stop\": \"STOP\","
          "\"state_opening\": \"OPENING\","
          "\"state_closing\": \"CLOSING\","
          "\"state_stopped\": \"STOPPED\","
        + position
        + "\"optimistic\": " + optimistic + ","
          "\"retain\": false"
          "}";
}

std::vector<StateMessage> CoverDevice::BuildStateMessages() const noexcept
{
    if (!m_tapOpen || !m_tapClose)
        return {};

    std::vector<StateMessage> messages;

    // Before the state: on STOPPED, Home Assistant takes the last position to tell whether the shutter is open or closed
    const auto filter = TryGetFilter();
    if (const auto position = filter ? filter->GetPosition() : std::nullopt)
        messages.push_back({ .Topic = BuildTopic("position"), .Payload = std::to_string(*position) });

    const char* state = m_tapOpen->GetStateAs<DigitalValue>()
        ? "OPENING"
        : m_tapClose->GetStateAs<DigitalValue>()
            ? "CLOSING"
            : "STOPPED";
    messages.push_back({ .Topic = BuildTopic("state"), .Payload = state });

    return messages;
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
