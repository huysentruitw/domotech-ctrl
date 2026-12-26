#include "ClimateFilter.h"

#include <PinFactory.h>

#include <algorithm>
#include <cmath>

namespace
{
    constexpr SettingDescriptor Settings[] =
    {
        { .Name = "DayTemperature", .Unit = SettingUnit::Celsius, .Default = 21.0f, .Min = 5.0f, .Max = 30.0f, .Step = 0.5f },
        { .Name = "NightTemperature", .Unit = SettingUnit::Celsius, .Default = 17.0f, .Min = 5.0f, .Max = 30.0f, .Step = 0.5f },
    };

    constexpr size_t DayTemperatureSetting = 0;
    constexpr size_t NightTemperatureSetting = 1;

    constexpr float Epsilon = 0.01f;
}

ClimateFilter::ClimateFilter(std::string_view id, IFilterStateStore* stateStore) noexcept
    : Filter(FilterType::Climate, id)
    , m_stateStore(stateStore)
    , m_stateChangedPin(PinFactory::CreateOutputPin<DigitalValue>("StateChanged"))
{
    m_inputPins = {
        PinFactory::CreateInputPin<TemperatureValue>("Temperature", this),
        PinFactory::CreateInputPin<DigitalValue>("Day", this),
        PinFactory::CreateInputPin<DigitalValue>("Night", this),
        PinFactory::CreateInputPin<DigitalValue>("Off", this),
    };

    m_outputPins = {
        PinFactory::CreateOutputPin<DigitalValue>("Valve"),
    };

    DefineSettings(Settings);
    LoadState();
}

void ClimateFilter::Every100Ms() noexcept
{
    if (m_timeSinceSwitchIn100Ms < MinimumSwitchIntervalIn100Ms)
        m_timeSinceSwitchIn100Ms++;

    Regulate();
    SendOutputsOnceAfterStart();
}

ClimateMode ClimateFilter::GetMode() const noexcept
{
    return m_mode;
}

ClimatePreset ClimateFilter::GetPreset() const noexcept
{
    return m_preset;
}

float ClimateFilter::GetTargetTemperature() const noexcept
{
    if (m_mode == ClimateMode::Off)
        return FrostProtectionTemperature;

    if (m_overrideTemperature)
        return *m_overrideTemperature;

    return GetSetting(m_preset == ClimatePreset::Day ? DayTemperatureSetting : NightTemperatureSetting);
}

std::optional<float> ClimateFilter::GetCurrentTemperature() const noexcept
{
    return m_currentTemperature;
}

bool ClimateFilter::IsHeating() const noexcept
{
    return ValveOutputPin()->GetStateAs<DigitalValue>();
}

void ClimateFilter::SetMode(ClimateMode mode) noexcept
{
    const bool changed = mode != m_mode;

    m_mode = mode;
    m_overrideTemperature.reset();

    if (changed)
        SaveState();

    OnCommand();
}

void ClimateFilter::SetPreset(ClimatePreset preset) noexcept
{
    const bool changed = m_mode != ClimateMode::Heat || preset != m_preset;

    m_mode = ClimateMode::Heat;
    m_preset = preset;
    m_overrideTemperature.reset();

    if (changed)
        SaveState();

    OnCommand();
}

void ClimateFilter::SetTargetTemperature(float temperature) noexcept
{
    if (!std::isfinite(temperature))
        return;

    m_overrideTemperature = std::round(std::clamp(temperature, MinTemperature, MaxTemperature) * 2.0f) / 2.0f;
    OnCommand();
}

std::weak_ptr<Pin> ClimateFilter::GetStateChangedPin() const noexcept
{
    return m_stateChangedPin;
}

void ClimateFilter::OnPinStateChanged(const Pin& pin) noexcept
{
    if (pin == TemperatureInputPin())
    {
        const auto temperature = pin.GetStateAs<TemperatureValue>();
        m_currentTemperature = temperature.IsKnown()
            ? std::optional<float>(static_cast<float>(temperature))
            : std::nullopt;

        NotifyStateChanged();
        Regulate();
        return;
    }

    if (!pin.GetStateAs<DigitalValue>())
        return;

    if (pin == DayInputPin())
        SetPreset(ClimatePreset::Day);
    else if (pin == NightInputPin())
        SetPreset(ClimatePreset::Night);
    else if (pin == OffInputPin())
        SetMode(ClimateMode::Off);
}

void ClimateFilter::Regulate() noexcept
{
    const bool heating = IsHeating();
    bool shouldHeat = heating;

    if (!m_currentTemperature)
    {
        shouldHeat = false;
    }
    else
    {
        const float target = GetTargetTemperature();
        if (heating && *m_currentTemperature >= target + Hysteresis - Epsilon)
            shouldHeat = false;
        else if (!heating && *m_currentTemperature <= target - Hysteresis + Epsilon)
            shouldHeat = true;
    }

    if (shouldHeat == heating || m_timeSinceSwitchIn100Ms < MinimumSwitchIntervalIn100Ms)
        return;

    ValveOutputPin()->SetState(DigitalValue(shouldHeat));
    m_timeSinceSwitchIn100Ms = 0;
    NotifyStateChanged();
}

void ClimateFilter::OnCommand() noexcept
{
    m_timeSinceSwitchIn100Ms = MinimumSwitchIntervalIn100Ms;
    NotifyStateChanged();
    Regulate();
}

void ClimateFilter::NotifyStateChanged() noexcept
{
    m_stateChangedPin->SetState(DigitalValue(!m_stateChangedPin->GetStateAs<DigitalValue>()));
}

void ClimateFilter::LoadState() noexcept
{
    if (!m_stateStore)
        return;

    m_stateStore->LoadState(GetId(),
        [&](std::string_view key, std::string_view value)
        {
            if (key == "Mode" && value == "Off")
                m_mode = ClimateMode::Off;
            else if (key == "Mode" && value == "Heat")
                m_mode = ClimateMode::Heat;
            else if (key == "Preset" && value == "Day")
                m_preset = ClimatePreset::Day;
            else if (key == "Preset" && value == "Night")
                m_preset = ClimatePreset::Night;
        });
}

void ClimateFilter::SaveState() const noexcept
{
    if (!m_stateStore)
        return;

    m_stateStore->SaveState(GetId(),
        [&](IniWriter& iniWriter)
        {
            iniWriter.WriteKeyValue("Mode", m_mode == ClimateMode::Off ? "Off" : "Heat");
            iniWriter.WriteKeyValue("Preset", m_preset == ClimatePreset::Night ? "Night" : "Day");
        });
}
