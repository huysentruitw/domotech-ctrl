#include "HeatingSourceFilter.h"

#include <PinFactory.h>

#include <string>

namespace
{
    constexpr SettingDescriptor Settings[] =
    {
        { .Name = "StartDelay", .Unit = SettingUnit::Seconds, .Default = 120.0f, .Min = 0.0f, .Max = 1800.0f, .Step = 1.0f },
        { .Name = "PumpOverrun", .Unit = SettingUnit::Seconds, .Default = 300.0f, .Min = 0.0f, .Max = 3600.0f, .Step = 1.0f },
    };

    constexpr size_t StartDelaySetting = 0;
    constexpr size_t PumpOverrunSetting = 1;
}

HeatingSourceFilter::HeatingSourceFilter(std::string_view id) noexcept
    : Filter(FilterType::HeatingSource, id)
{
    for (size_t i = 0; i < NumberOfDemandInputs; i++)
        m_inputPins.push_back(PinFactory::CreateInputPin<DigitalValue>("Demand" + std::to_string(i + 1), this));

    m_outputPins = {
        PinFactory::CreateOutputPin<DigitalValue>("Boiler"),
        PinFactory::CreateOutputPin<DigitalValue>("Pump"),
    };

    DefineSettings(Settings);
}

void HeatingSourceFilter::Every100Ms() noexcept
{
    // The boiler can have been on until the restart, so let the pump cool it down. Not in the constructor, as the
    // settings are not known there yet
    if (m_startOverrun)
    {
        m_startOverrun = false;
        if (!IsBoilerOn())
            m_overrunLeftIn100Ms = static_cast<uint32_t>(GetSetting(PumpOverrunSetting) * 10);
    }

    Update(true);
    SendOutputsOnceAfterStart();
}

void HeatingSourceFilter::OnPowerLost() noexcept
{
    m_startOverrun = false;
}

bool HeatingSourceFilter::IsBoilerOn() const noexcept
{
    return BoilerOutputPin()->GetStateAs<DigitalValue>();
}

bool HeatingSourceFilter::IsPumpOn() const noexcept
{
    return PumpOutputPin()->GetStateAs<DigitalValue>();
}

void HeatingSourceFilter::OnPinStateChanged(const Pin&) noexcept
{
    Update(false);
}

void HeatingSourceFilter::Update(bool timePassed) noexcept
{
    const uint32_t startDelay = static_cast<uint32_t>(GetSetting(StartDelaySetting) * 10);
    bool boilerOn = IsBoilerOn();

    if (HasDemand())
    {
        if (!boilerOn && timePassed)
            m_demandDurationIn100Ms++;

        if (!boilerOn && m_demandDurationIn100Ms >= startDelay)
        {
            boilerOn = true;
            m_overrunLeftIn100Ms = 0;
        }
    }
    else
    {
        m_demandDurationIn100Ms = 0;

        if (boilerOn)
        {
            boilerOn = false;
            m_overrunLeftIn100Ms = static_cast<uint32_t>(GetSetting(PumpOverrunSetting) * 10);
        }
        else if (timePassed && m_overrunLeftIn100Ms > 0)
        {
            m_overrunLeftIn100Ms--;
        }
    }

    BoilerOutputPin()->SetState(DigitalValue(boilerOn));
    PumpOutputPin()->SetState(DigitalValue(boilerOn || m_overrunLeftIn100Ms > 0));
}

bool HeatingSourceFilter::HasDemand() const noexcept
{
    for (const auto& pin : m_inputPins)
    {
        if (pin->GetStateAs<DigitalValue>())
            return true;
    }

    return false;
}
