#include "ClimateDevice.h"
#include "FormatTemperature.h"

#include <PinFactory.h>

#include <cstdio>
#include <cstdlib>
#include <string>

namespace
{
    constexpr const char* GetModePayload(ClimateMode mode) noexcept
    {
        switch (mode)
        {
            case ClimateMode::Off: return "off";
            case ClimateMode::Heat: return "heat";
            case ClimateMode::Auto: return "auto";
        }

        return "None";
    }

    std::string FormatNumber(float value) noexcept
    {
        char text[16];
        snprintf(text, sizeof(text), "%g", value);
        return text;
    }
}

ClimateDevice::ClimateDevice(std::string_view id, const std::weak_ptr<ClimateFilter>& filter, const std::weak_ptr<IEventBus>& eventBus) noexcept
    : Device(id, filter, eventBus)
{
}

std::string ClimateDevice::BuildDiscoveryTopic() const noexcept
{
    return BuildDiscoveryTopicFor("climate");
}

std::string ClimateDevice::BuildDiscoveryPayload() const noexcept
{
    return "{"
        + BuildCommonProperties()
        + "\"modes\": [\"off\",\"heat\",\"auto\"],"
        + BuildTopicProperty("mode_state_topic", "mode")
        + BuildTopicProperty("mode_command_topic", "mode/set")
        + "\"preset_modes\": [\"day\",\"night\"],"
        + BuildTopicProperty("preset_mode_state_topic", "preset")
        + BuildTopicProperty("preset_mode_command_topic", "preset/set")
        + BuildTopicProperty("current_temperature_topic", "temp/current")
        + BuildTopicProperty("temperature_state_topic", "temp")
        + BuildTopicProperty("temperature_command_topic", "temp/set")
        + BuildTopicProperty("action_topic", "action")
        + "\"temperature_unit\": \"C\","
          "\"temp_step\": 0.5,"
          "\"precision\": 0.5,"
          "\"min_temp\": " + FormatNumber(ClimateFilter::MinTemperature) + ","
          "\"max_temp\": " + FormatNumber(ClimateFilter::MaxTemperature) + ","
          "\"optimistic\": false,"
          "\"retain\": false"
          "}";
}

std::vector<StateMessage> ClimateDevice::BuildStateMessages() const noexcept
{
    const auto filter = TryGetFilter();
    if (!filter)
        return {};

    const bool off = filter->GetMode() == ClimateMode::Off;
    const char* action = filter->IsHeating() ? "heating" : off ? "off" : "idle";
    const char* preset = off ? "none" : filter->GetPreset() == ClimatePreset::Day ? "day" : "night";

    return {
        { .Topic = BuildTopic("mode"), .Payload = GetModePayload(filter->GetMode()) },
        { .Topic = BuildTopic("preset"), .Payload = preset },
        { .Topic = BuildTopic("temp"), .Payload = FormatTemperature(filter->GetTargetTemperature()) },
        { .Topic = BuildTopic("action"), .Payload = action },
        { .Topic = BuildTopic("temp/current"), .Payload = FormatTemperature(filter->GetCurrentTemperature()) },
    };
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
        else if (command == "auto")
            filter->SetMode(ClimateMode::Auto);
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
