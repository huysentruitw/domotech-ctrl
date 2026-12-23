#include "PushButtonTemperatureModule.h"

#include <PinFactory.h>

static const uint8_t ButtonMasks6[6] = { 0x10, 0x20, 0x08, 0x04, 0x02, 0x01 };

PushButtonTemperatureModule::PushButtonTemperatureModule(const Bus& bus, const uint8_t address, const uint8_t numberOfButtons) noexcept
    : Module(bus, address, ModuleType::PushButtonWithTemperature)
    , m_numberOfButtons(numberOfButtons)
{
    // Output pins: one per button, followed by the temperature
    m_outputPins.reserve(m_numberOfButtons + 1);
    for (uint8_t i = 0; i < m_numberOfButtons; ++i)
        m_outputPins.emplace_back(PinFactory::CreateOutputPin<DigitalValue>());

    m_outputPins.emplace_back(PinFactory::CreateOutputPin<TemperatureValue>());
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

    m_isAnswering = response.Success;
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
            auto temperature = TryRequestTemperature();
            if (temperature != std::nullopt)
                TemperaturePin()->SetState(temperature.value());
        }

        // After a timeout, keep asking until the temperature is known again
        m_stateInSync = TemperaturePin()->GetStateAs<TemperatureValue>().IsKnown();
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

void PushButtonTemperatureModule::Every100Ms() noexcept
{
    if (m_isAnswering)
    {
        m_timeNotAnsweringIn100Ms = 0;
        return;
    }

    if (m_timeNotAnsweringIn100Ms >= TemperatureTimeoutIn100Ms || ++m_timeNotAnsweringIn100Ms < TemperatureTimeoutIn100Ms)
        return;

    TemperaturePin()->SetState(TemperatureValue::Unknown());
    m_stateInSync = false; // Ask for the temperature as soon as the module answers again
}

std::optional<TemperatureValue> PushButtonTemperatureModule::TryRequestTemperature() noexcept
{
    auto response = Exchange(0x1000, false); // CMD0 - Request status (HSB set to indicate temperature status)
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
