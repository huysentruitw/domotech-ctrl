#include "PushButtonLedModule.h"

#include <PinFactory.h>

static const uint8_t ButtonMasks4[8] = { 0x08, 0x04, 0x02, 0x01 };

PushButtonLedModule::PushButtonLedModule(const Bus& bus, const uint8_t address, const uint8_t numberOfButtons) noexcept
    : Module(bus, address, ModuleType::PushButtonWithLed)
    , m_numberOfButtons(numberOfButtons)
{
    m_outputPins.reserve(m_numberOfButtons);
    m_inputPins.reserve(m_numberOfButtons);
    for (uint8_t i = 0; i < m_numberOfButtons; ++i)
    {
        m_outputPins.emplace_back(PinFactory::CreateOutputPin<DigitalValue>());
        m_inputPins.emplace_back(PinFactory::CreateInputPin<DigitalValue>(this));
    }
}

std::unique_ptr<PushButtonLedModule> PushButtonLedModule::CreateFromInitialData(const Bus& bus, const uint8_t address, const uint16_t initialData) noexcept
{
    return std::make_unique<PushButtonLedModule>(bus, address, (initialData >> 12) & 0x0F);
}

uint16_t PushButtonLedModule::GenerateInitialData() const noexcept
{
    return static_cast<uint16_t>(m_numberOfButtons) << 12;
}

ProcessResponse PushButtonLedModule::Process() noexcept
{
    const auto forceDataExchange = m_hasPressedButtons;
    auto response = Exchange(0x06, forceDataExchange); // CMD6 - Request button state

    if (!response.Success)
        return { .Success = false };

    if (response.RespondedWithTypeAndData)
    {
        for (uint8_t i = 0; i < m_numberOfButtons; ++i)
            m_outputPins[i]->SetState(MapButtonState(i, response.Data));

        m_hasPressedButtons = (response.Data & 0x0FFF) != 0;
        return { .Success = true, .BoostPriority = m_hasPressedButtons };
    }

    if (m_hasPressedButtons)
    {
        m_hasPressedButtons = false;
        for (const auto& pin : m_outputPins)
            pin->SetState(DigitalValue(false));
    }

    return { .Success = true };
}

void PushButtonLedModule::OnPinStateChanged(const Pin& pin) noexcept
{
    int8_t index = FindIndex(pin, m_inputPins);
    if (index >= 0)
        UpdateLed(index, pin.GetStateAs<DigitalValue>());
}

void PushButtonLedModule::UpdateLed(const uint8_t ledIndex, const DigitalValue newValue) noexcept
{
    uint16_t command = newValue ? 0x01 : 0x02; // CMD1 - Set LED ON, CMD2 - Set LED OFF
    Exchange(command | (0x80 >> ledIndex), true);
}

DigitalValue PushButtonLedModule::MapButtonState(const uint8_t buttonIndex, const uint16_t data) const noexcept
{
    if (m_numberOfButtons == 4)
        return DigitalValue((data & ButtonMasks4[buttonIndex]) != 0);

    return DigitalValue(false);
}
