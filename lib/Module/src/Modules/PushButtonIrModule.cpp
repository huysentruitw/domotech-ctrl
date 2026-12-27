#include "PushButtonIrModule.h"

#include <PinFactory.h>

#include <iterator>

namespace
{
    // The same order as on the module with a temperature sensor
    constexpr uint8_t ButtonMasks[] = { 0x10, 0x20, 0x08, 0x04, 0x02, 0x01 };

    constexpr uint16_t AnyButtonMask = 0x003F; // Bits 8 to 11 repeat the lowest four buttons
    constexpr uint16_t IrCodeReceivedMask = 0xF000;

    // Two versions of this module exist, with the same type number. The old one (68HC11) only looks at the lowest 4 bits
    // of a command about IR codes, the new one (PIC16F877) needs all of them. These commands work for both.

    // Not CMD6 as for the other push button modules: the old version sends a part of the IR code for it, the new one nothing
    constexpr uint16_t RequestStatus = 0x0000; // CMD0 - Request button state, the module then forgets the presses it reported
    constexpr uint16_t ClearIrCode = 0xFF1E; // Clear the received IR code, without switching on the LED of the receiver
}

PushButtonIrModule::PushButtonIrModule(const Bus& bus, const uint8_t address) noexcept
    : Module(bus, address, ModuleType::PushButtonWithIr)
{
    m_outputPins.reserve(std::size(ButtonMasks));
    for (size_t i = 0; i < std::size(ButtonMasks); ++i)
        m_outputPins.emplace_back(PinFactory::CreateOutputPin<DigitalValue>());
}

std::unique_ptr<PushButtonIrModule> PushButtonIrModule::CreateFromInitialData(const Bus& bus, const uint8_t address, const uint16_t initialData) noexcept
{
    // This module does not report its number of buttons: where the others do, it reports whether it received an IR code
    return std::make_unique<PushButtonIrModule>(bus, address);
}

uint16_t PushButtonIrModule::GenerateInitialData() const noexcept
{
    return 0;
}

ProcessResponse PushButtonIrModule::Process() noexcept
{
    const auto response = Exchange(RequestStatus, m_hasPressedButtons);

    if (!response.Success)
        return { .Success = false };

    const uint16_t data = response.RespondedWithTypeAndData ? response.Data : 0;
    SetButtons(data);

    // Until its IR code is cleared, the module gives the long answer to every poll. If this fails, the next poll reports
    // the code again
    if ((data & IrCodeReceivedMask) != 0)
        Exchange(ClearIrCode, true);

    return { .Success = true, .BoostPriority = m_hasPressedButtons };
}

void PushButtonIrModule::SetButtons(const uint16_t data) noexcept
{
    m_hasPressedButtons = (data & AnyButtonMask) != 0;

    for (size_t i = 0; i < std::size(ButtonMasks); ++i)
        m_outputPins[i]->SetState(DigitalValue((data & ButtonMasks[i]) != 0));
}
