#include "PushButtonIrModule.h"

#include <PinFactory.h>

#include <algorithm>
#include <iterator>
#include <string>
#include <utility>

namespace
{
    constexpr uint8_t ButtonMasks[PushButtonIrModule::NumberOfButtons] = { 0x10, 0x20, 0x08, 0x04, 0x02, 0x01 };

    constexpr uint16_t AnyButtonMask = 0x003F;
    constexpr uint16_t IrCodeReceivedMask = 0xF000;

    constexpr uint16_t RequestStatus = 0x0000; // CMD0 - Request button state
    constexpr uint16_t ReadIrCode = 0xFF00; // CMD1..CMD13 - Read the next 4 lengths of the received IR code
    constexpr uint16_t ClearIrCode = 0xFF1E; // CMD14 - Clear received IR code
    constexpr uint16_t AcceptIrCode = 0xFF1F; // CMD15 - Blink the LED, and clear received IR code once the key is released

    constexpr uint8_t LengthsPerRead = 4;

    std::string GetStoredKey(uint8_t output) noexcept
    {
        return "IrCode." + std::to_string(output);
    }
}

PushButtonIrModule::PushButtonIrModule(const Bus& bus, const uint8_t address) noexcept
    : Module(bus, address, ModuleType::PushButtonWithIr, InputPriority)
{
    constexpr size_t NumberOfOutputs = NumberOfButtons + MaxIrCodes;
    m_outputPins.reserve(NumberOfOutputs);
    for (size_t i = 0; i < NumberOfOutputs; ++i)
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

PushButtonIrModule* PushButtonIrModule::TryCast(Module* module) noexcept
{
    return module && module->GetType() == ModuleType::PushButtonWithIr ? static_cast<PushButtonIrModule*>(module) : nullptr;
}

ProcessResponse PushButtonIrModule::Process() noexcept
{
    const auto response = Exchange(RequestStatus, m_hasPressedButtons);

    if (!response.Success)
        return { .Success = false };

    const uint16_t data = response.RespondedWithTypeAndData ? response.Data : 0;
    SetButtons(data);

    if ((data & IrCodeReceivedMask) != 0)
        ProcessIrCode();
    else
        ReleaseIrCode();

    return { .Success = true, .BoostPriority = m_hasPressedButtons || m_isIrCodeHeld };
}

void PushButtonIrModule::SetButtons(const uint16_t data) noexcept
{
    m_hasPressedButtons = (data & AnyButtonMask) != 0;

    for (size_t i = 0; i < std::size(ButtonMasks); ++i)
        m_outputPins[i]->SetState(DigitalValue((data & ButtonMasks[i]) != 0));
}

void PushButtonIrModule::ProcessIrCode() noexcept
{
    // The code stays until the key is released, so there is no need to read it again
    if (m_isIrCodeHeld)
    {
        Exchange(AcceptIrCode, true);
        return;
    }

    IrCode code;
    if (!TryReadIrCode(code))
        return; // Try again at the next poll

    const auto output = m_isLearning ? std::nullopt : FindIrCode(code);
    if (code.IsEmpty() || (!m_isLearning && !output))
    {
        Exchange(ClearIrCode, true);
        return;
    }

    m_isIrCodeHeld = true;
    Exchange(AcceptIrCode, true);

    if (m_isLearning)
    {
        m_isLearning = false;
        m_capturedCode = code;
        return;
    }

    m_irCodeOutput = output;
    m_outputPins[*output]->SetState(DigitalValue(true));
}

// Reading a whole code takes the bus for a while, so this stops as soon as it cannot be one of the learned codes
bool PushButtonIrModule::TryReadIrCode(IrCode& code) const noexcept
{
    const auto canMatch = [&](const std::optional<IrCode>& learned) { return learned && learned->StartsWith(code); };

    for (uint16_t part = 1; part <= IrCode::MaxLengths / LengthsPerRead; part++)
    {
        if (!m_isLearning && std::none_of(m_irCodes.begin(), m_irCodes.end(), canMatch))
            return true;

        const auto response = Exchange(ReadIrCode | part, true);
        if (!response.Success || !response.RespondedWithTypeAndData)
            return false;

        for (uint8_t i = 0; i < LengthsPerRead; i++)
        {
            if (!code.Add((response.Data >> (i * 4)) & 0x0F))
                return true; // A length of 0 ends the code
        }
    }

    return true;
}

void PushButtonIrModule::ReleaseIrCode() noexcept
{
    m_isIrCodeHeld = false;

    if (const auto output = std::exchange(m_irCodeOutput, std::nullopt))
        m_outputPins[*output]->SetState(DigitalValue(false));
}

void PushButtonIrModule::OnStoppedAnswering() noexcept
{
    ReleaseIrCode();
}

void PushButtonIrModule::StartLearning() noexcept
{
    m_isLearning = !m_capturedCode;
}

void PushButtonIrModule::StopLearning() noexcept
{
    m_isLearning = false;
    m_capturedCode.reset();
}

bool PushButtonIrModule::HasIrCode(uint8_t output) const noexcept
{
    return IsIrCodeOutput(output) && m_irCodes[output - NumberOfButtons];
}

std::optional<uint8_t> PushButtonIrModule::FindIrCode(const IrCode& received) const noexcept
{
    for (uint8_t i = 0; i < MaxIrCodes; i++)
    {
        if (m_irCodes[i] && m_irCodes[i]->Matches(received))
            return NumberOfButtons + i;
    }

    return std::nullopt;
}

void PushButtonIrModule::SetIrCode(uint8_t output, const std::optional<IrCode>& code) noexcept
{
    m_irCodes[output - NumberOfButtons] = code;
}

bool PushButtonIrModule::HasDuplicateIrCodes() const noexcept
{
    for (uint8_t i = 0; i < MaxIrCodes; i++)
    {
        if (m_irCodes[i] && FindIrCode(*m_irCodes[i]) != NumberOfButtons + i)
            return true;
    }

    return false;
}

void PushButtonIrModule::WriteStoredData(IniWriter& iniWriter) const noexcept
{
    for (uint8_t i = 0; i < MaxIrCodes; i++)
    {
        if (m_irCodes[i])
            iniWriter.WriteKeyValue(GetStoredKey(NumberOfButtons + i), m_irCodes[i]->Format());
    }
}

void PushButtonIrModule::LoadStoredData(std::string_view key, std::string_view value) noexcept
{
    for (uint8_t i = 0; i < MaxIrCodes; i++)
    {
        if (key == GetStoredKey(NumberOfButtons + i))
            m_irCodes[i] = IrCode::TryParse(value);
    }
}
