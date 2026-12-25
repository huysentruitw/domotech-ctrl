#include "ClimateDevice.h"

#include <PinFactory.h>

#include <cstdio>
#include <cstdlib>
#include <string>

ClimateDevice::ClimateDevice(std::string_view id, const std::weak_ptr<ClimateFilter>& filter, const std::weak_ptr<IEventBus>& eventBus) noexcept
    : Device(id, filter, eventBus)
{
}

bool ClimateDevice::BuildDiscoveryTopic(char* buffer, size_t bufferLength) const noexcept
{
    std::string_view id = GetId();
    int required = snprintf(buffer, bufferLength, "homeassistant/climate/%.*s/config", (int)id.length(), id.data());
    return required >= 0 && static_cast<size_t>(required) < bufferLength;
}

bool ClimateDevice::BuildDiscoveryPayload(char* buffer, size_t bufferLength) const noexcept
{
    const int length = (int)GetId().length();
    const char* id = GetId().data();
    const std::string_view device = GetJsonDevice();

    int required = snprintf(buffer, bufferLength,
        "{"
        "\"unique_id\": \"%.*s\","
        "\"name\": null,"
        "\"device\": %.*s,"
        "%s,"
        "\"modes\": [\"off\",\"heat\"],"
        "\"mode_state_topic\": \"domo/dev/%.*s/mode\","
        "\"mode_command_topic\": \"domo/dev/%.*s/mode/set\","
        "\"preset_modes\": [\"day\",\"night\"],"
        "\"preset_mode_state_topic\": \"domo/dev/%.*s/preset\","
        "\"preset_mode_command_topic\": \"domo/dev/%.*s/preset/set\","
        "\"current_temperature_topic\": \"domo/dev/%.*s/temp/current\","
        "\"temperature_state_topic\": \"domo/dev/%.*s/temp\","
        "\"temperature_command_topic\": \"domo/dev/%.*s/temp/set\","
        "\"action_topic\": \"domo/dev/%.*s/action\","
        "\"temperature_unit\": \"C\","
        "\"temp_step\": 0.5,"
        "\"precision\": 0.5,"
        "\"min_temp\": %g,"
        "\"max_temp\": %g,"
        "\"optimistic\": false,"
        "\"retain\": false"
        "}",
        length, id, (int)device.length(), device.data(), GetJsonAvailability(), length, id, length, id, length, id,
        length, id, length, id, length, id, length, id, length, id,
        ClimateFilter::MinTemperature, ClimateFilter::MaxTemperature);

    return required >= 0 && static_cast<size_t>(required) < bufferLength;
}

bool ClimateDevice::BuildStateMessages(StateMessageList& list) const noexcept
{
    auto filter = TryGetFilter();
    if (!filter)
        return false;

    std::string_view id = GetId();
    auto add = [&](const char* subtopic, const char* format, auto value)
    {
        StateMessage message{};
        snprintf(message.Topic, sizeof(message.Topic), "domo/dev/%.*s/%s", (int)id.size(), id.data(), subtopic);
        snprintf(message.Payload, sizeof(message.Payload), format, value);
        message.Retain = false;
        return list.Add(message);
    };

    const bool off = filter->GetMode() == ClimateMode::Off;
    const char* action = filter->IsHeating() ? "heating" : off ? "off" : "idle";
    const char* preset = off ? "none" : filter->GetPreset() == ClimatePreset::Day ? "day" : "night";

    bool added = add("mode", "%s", off ? "off" : "heat")
        && add("preset", "%s", preset)
        && add("temp", "%.1f", filter->GetTargetTemperature())
        && add("action", "%s", action);

    if (const auto current = filter->GetCurrentTemperature())
        added = added && add("temp/current", "%.1f", *current);
    else
        added = added && add("temp/current", "%s", "None");

    return added;
}

bool ClimateDevice::IsAvailable() const noexcept
{
    const auto filter = TryGetFilter();
    return filter && IsReachable(filter->GetValveOutputPin());
}

void ClimateDevice::SubscribeToStateChanges() noexcept
{
    if (m_tap)
        return;

    auto filter = TryGetFilter();
    if (!filter)
        return;

    m_tap = PinFactory::CreateInputPin<DigitalValue>(this);
    Pin::Connect(m_tap, filter->GetStateChangedPin());
}

void ClimateDevice::ProcessCommand(std::string_view subtopic, std::string_view command) const noexcept
{
    auto filter = TryGetFilter();
    if (!filter)
        return;

    if (subtopic == "mode/set")
    {
        if (command == "heat")
            filter->SetMode(ClimateMode::Heat);
        else if (command == "off")
            filter->SetMode(ClimateMode::Off);
    }
    else if (subtopic == "preset/set")
    {
        if (command == "day")
            filter->SetPreset(ClimatePreset::Day);
        else if (command == "night")
            filter->SetPreset(ClimatePreset::Night);
    }
    else if (subtopic == "temp/set")
    {
        const std::string text(command);
        char* end = nullptr;
        const float temperature = strtof(text.c_str(), &end);
        if (end != text.c_str() && *end == '\0')
            filter->SetTargetTemperature(temperature);
    }
}

void ClimateDevice::OnPinStateChanged(const Pin&) noexcept
{
    if (m_tap)
        EnqueuePublishState();
}
