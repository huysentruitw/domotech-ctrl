#include "PushButtonIrModule.h"

#include <PinFactory.h>

#include <iterator>

namespace
{
    constexpr uint8_t ButtonMasks[] = { 0x10, 0x20, 0x08, 0x04, 0x02, 0x01 };

    constexpr uint16_t AnyButtonMask = 0x003F;
    constexpr uint16_t IrCodeReceivedMask = 0xF000;

    constexpr uint16_t RequestStatus = 0x0000; // CMD0 - Request button state
    constexpr uint16_t ClearIrCode = 0xFF1E; // CMD14 - Clear received IR code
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
