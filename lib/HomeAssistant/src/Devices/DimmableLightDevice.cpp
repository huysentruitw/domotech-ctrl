#include "DimmableLightDevice.h"

#include <PinFactory.h>

DimmableLightDevice::DimmableLightDevice(std::string_view id, const std::weak_ptr<DimmerFilter>& filter, const std::weak_ptr<IEventBus>& eventBus) noexcept
    : Device(id, filter, eventBus)
{
}

bool DimmableLightDevice::BuildDiscoveryTopic(char* buffer, size_t bufferLength) const noexcept
{
    std::string_view id = GetId();
    int required = snprintf(buffer, bufferLength, "homeassistant/light/%.*s/config", (int)id.length(), id.data());
    return required >= 0 && static_cast<size_t>(required) < bufferLength;
}

bool DimmableLightDevice::BuildDiscoveryPayload(char* buffer, size_t bufferLength) const noexcept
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
        "\"brightness_scale\": 100,"
        "\"brightness_state_topic\": \"domo/dev/%.*s/brightness\","
        "\"brightness_command_topic\": \"domo/dev/%.*s/brightness/set\","
        "\"payload_on\": \"ON\","
        "\"payload_off\": \"OFF\","
        "\"optimistic\": false,"
        "\"retain\": false"
        "}",
        (int)id.length(), id.data(),
        (int)device.length(), device.data(),
        GetJsonAvailability(),
        (int)id.length(), id.data(),
        (int)id.length(), id.data(),
        (int)id.length(), id.data(),
        (int)id.length(), id.data());

    return required >= 0 && static_cast<size_t>(required) < bufferLength;        
}

bool DimmableLightDevice::BuildStateMessages(StateMessageList& list) const noexcept
{
    if (!m_tap)
        return false;

    std::string_view id = GetId();
    const auto state = m_tap->GetStateAs<DimmerControlValue>();

    // Emit status
    uint8_t percentage = state.GetPercentage();
    {
        StateMessage message{};
        snprintf(message.Topic, sizeof(message.Topic), "domo/dev/%.*s/state", (int)id.size(), id.data());
        snprintf(message.Payload, sizeof(message.Payload), percentage > 0 ? "ON" : "OFF");
        message.Retain = true;
        if (!list.Add(message))
            return false;
    }

    // Emit brightness
    if (percentage > 0)
    {
        StateMessage message{};
        snprintf(message.Topic, sizeof(message.Topic), "domo/dev/%.*s/brightness", (int)id.size(), id.data());
        snprintf(message.Payload, sizeof(message.Payload), "%d", percentage);
        if (!list.Add(message))
            return false;
    }

    return true;
}

bool DimmableLightDevice::IsAvailable() const noexcept
{
    const auto filter = TryGetFilter();
    return filter && IsReachable(filter->GetControlOutputPin());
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
