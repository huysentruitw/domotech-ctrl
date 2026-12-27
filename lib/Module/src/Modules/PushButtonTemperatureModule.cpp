#include "PushButtonTemperatureModule.h"

#include <PinFactory.h>

static const uint8_t ButtonMasks6[6] = { 0x10, 0x20, 0x08, 0x04, 0x02, 0x01 };

namespace
{
    // In steps of what the sensor measures: a finer offset would shift the temperatures at which a thermostat switches
    constexpr SettingDescriptor Settings[] =
    {
        { .Name = "TemperatureOffset", .Unit = SettingUnit::Celsius, .Default = 0.0f, .Min = -5.0f, .Max = 5.0f, .Step = 0.5f },
    };

    constexpr size_t TemperatureOffsetSetting = 0;
}

PushButtonTemperatureModule::PushButtonTemperatureModule(const Bus& bus, const uint8_t address, const uint8_t numberOfButtons) noexcept
    : Module(bus, address, ModuleType::PushButtonWithTemperature, InputPriority)
    , m_numberOfButtons(numberOfButtons)
{
    // Output pins: one per button, followed by the temperature
    m_outputPins.reserve(m_numberOfButtons + 1);
    for (uint8_t i = 0; i < m_numberOfButtons; ++i)
        m_outputPins.emplace_back(PinFactory::CreateOutputPin<DigitalValue>());

    m_outputPins.emplace_back(PinFactory::CreateOutputPin<TemperatureValue>());

    DefineSettings(Settings);
}

std::unique_ptr<PushButtonTemperatureModule> PushButtonTemperatureModule::CreateFromInitialData(const Bus& bus, const uint8_t address, const uint16_t initialData) noexcept
{
    return std::make_unique<PushButtonTemperatureModule>(bus, address, (initialData >> 12) & 0x0F);
}

uint16_t PushButtonTemperatureModule::GenerateInitialData() const noexcept
{
    return static_cast<uint16_t>(m_numberOfButtons) << 12;
}

ProcessResponse PushButtonTemperatureModule::Process() noexcept
{
    const bool forceDataExchange = !m_stateInSync || m_hasPressedButtons;
    auto response = Exchange(0x06, forceDataExchange); // CMD6 - Request button state

    if (!response.Success)
        return { .Success = false };

    if (response.RespondedWithTypeAndData)
    {
        for (uint8_t i = 0; i < m_numberOfButtons; ++i)
            m_outputPins[i]->SetState(MapButtonState(i, response.Data));

        m_hasPressedButtons = (response.Data & 0x0FFF) != 0;

        if (!m_stateInSync || (!m_hasPressedButtons && !forceDataExchange))
        {
            // Request temperature when no buttons are pressed and exchange was initiated by module
            auto temperature = TryRequestTemperature(!m_stateInSync);
            if (temperature != std::nullopt)
            {
                SetMeasuredTemperature(temperature.value());

                // Only in sync with a reading: the module reports a temperature by itself only when it changes
                m_stateInSync = true;
            }
        }

        return { .Success = true, .BoostPriority = m_hasPressedButtons };
    }

    if (m_hasPressedButtons)
    {
        m_hasPressedButtons = false;
        for (uint8_t i = 0; i < m_numberOfButtons; ++i)
            m_outputPins[i]->SetState(DigitalValue(false));
    }

    return { .Success = true };
}

void PushButtonTemperatureModule::OnStoppedAnswering() noexcept
{
    m_stateInSync = false;
    SetMeasuredTemperature(TemperatureValue());
}

void PushButtonTemperatureModule::OnSettingsChanged() noexcept
{
    // The module reports a temperature only when it changes, so correct the last one instead of waiting for the next
    UpdateTemperaturePin();
}

void PushButtonTemperatureModule::SetMeasuredTemperature(TemperatureValue temperature) noexcept
{
    m_measuredTemperature = temperature;
    UpdateTemperaturePin();
}

void PushButtonTemperatureModule::UpdateTemperaturePin() noexcept
{
    TemperaturePin()->SetState(m_measuredTemperature.IsKnown()
        ? TemperatureValue(static_cast<float>(m_measuredTemperature) + GetSetting(TemperatureOffsetSetting))
        : TemperatureValue());
}

std::optional<TemperatureValue> PushButtonTemperatureModule::TryRequestTemperature(const bool forceDataExchange) noexcept
{
    auto response = Exchange(0x1000, forceDataExchange); // CMD0 - Request status (HSB set to indicate temperature status)
    if (!response.Success || !response.RespondedWithTypeAndData)
        return std::nullopt;

    uint16_t raw = response.Data & 0x01FF; // Mask 9 bits
    uint16_t extended = raw & 0x100 ? raw | 0xFE00 : raw; // Sign-extension for int16_t
    return TemperatureValue(static_cast<int16_t>(extended) * 0.5f);
}

DigitalValue PushButtonTemperatureModule::MapButtonState(const uint8_t buttonIndex, const uint16_t data) const noexcept
{
    if (m_numberOfButtons == 6)
        return DigitalValue((data & ButtonMasks6[buttonIndex]) != 0);

    return DigitalValue(false);
}
