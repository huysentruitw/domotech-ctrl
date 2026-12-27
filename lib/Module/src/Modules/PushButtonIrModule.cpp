#include "PushButtonIrModule.h"

#include <PinFactory.h>

#include <algorithm>
#include <charconv>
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

    constexpr std::string_view RemoteKeyPrefix = "RemoteKey."; // Followed by the index of the output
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
        ReleaseRemoteKey();

    return { .Success = true, .BoostPriority = m_hasPressedButtons || m_isRemoteKeyHeld };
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
    if (m_isRemoteKeyHeld)
    {
        Exchange(AcceptIrCode, true);
        return;
    }

    IrCode code;
    if (!TryReadIrCode(code))
        return; // Try again at the next poll

    const auto output = m_isLearning ? std::nullopt : FindRemoteKey(code);
    if (code.IsEmpty() || (!m_isLearning && !output))
    {
        Exchange(ClearIrCode, true);
        return;
    }

    m_isRemoteKeyHeld = true;
    Exchange(AcceptIrCode, true);

    if (m_isLearning)
    {
        m_isLearning = false;
        m_capturedCode = code;
        return;
    }

    m_pressedOutput = output;
    m_outputPins[*output]->SetState(DigitalValue(true));
}

// Reading a whole code takes the bus for a while, so this stops as soon as it cannot be one of the learned keys
bool PushButtonIrModule::TryReadIrCode(IrCode& code) const noexcept
{
    for (uint16_t part = 1; part <= IrCode::MaxLengths / LengthsPerRead; part++)
    {
        if (!m_isLearning && !CanBeRemoteKey(code))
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

bool PushButtonIrModule::CanBeRemoteKey(const IrCode& start) const noexcept
{
    return std::any_of(m_remoteKeys.begin(), m_remoteKeys.end(), [&](const auto& key) { return key && key->StartsWith(start); });
}

void PushButtonIrModule::ReleaseRemoteKey() noexcept
{
    m_isRemoteKeyHeld = false;

    if (const auto output = std::exchange(m_pressedOutput, std::nullopt))
        m_outputPins[*output]->SetState(DigitalValue(false));
}

void PushButtonIrModule::OnStoppedAnswering() noexcept
{
    ReleaseRemoteKey();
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

bool PushButtonIrModule::HasRemoteKey(uint8_t output) const noexcept
{
    return output >= NumberOfButtons && output < m_outputPins.size();
}

const std::optional<IrCode>& PushButtonIrModule::GetRemoteKey(uint8_t output) const noexcept
{
    static const std::optional<IrCode> none;
    return HasRemoteKey(output) ? m_remoteKeys[output - NumberOfButtons] : none;
}

bool PushButtonIrModule::SetRemoteKey(uint8_t output, const std::optional<IrCode>& code) noexcept
{
    if (output < NumberOfButtons || output >= NumberOfButtons + MaxRemoteKeys)
        return false;

    while (m_outputPins.size() <= output)
    {
        m_outputPins.emplace_back(PinFactory::CreateOutputPin<DigitalValue>());
        m_remoteKeys.emplace_back();
    }

    if (m_pressedOutput == output)
        ReleaseRemoteKey();

    m_remoteKeys[output - NumberOfButtons] = code;
    return true;
}

void PushButtonIrModule::RemoveUnusedOutputs() noexcept
{
    while (!m_remoteKeys.empty() && !m_remoteKeys.back() && !m_outputPins.back()->IsConnected())
    {
        m_remoteKeys.pop_back();
        m_outputPins.pop_back();
    }
}

std::optional<uint8_t> PushButtonIrModule::FindRemoteKey(const IrCode& code) const noexcept
{
    for (size_t i = 0; i < m_remoteKeys.size(); i++)
    {
        if (m_remoteKeys[i] && m_remoteKeys[i]->Matches(code))
            return (uint8_t)(NumberOfButtons + i);
    }

    return std::nullopt;
}

std::optional<uint8_t> PushButtonIrModule::FindFreeOutput() const noexcept
{
    for (size_t i = 0; i < m_remoteKeys.size(); i++)
    {
        if (!m_remoteKeys[i] && !m_outputPins[NumberOfButtons + i]->IsConnected())
            return (uint8_t)(NumberOfButtons + i);
    }

    return m_remoteKeys.size() < MaxRemoteKeys ? std::optional((uint8_t)m_outputPins.size()) : std::nullopt;
}

void PushButtonIrModule::WriteStoredData(IniWriter& iniWriter) const noexcept
{
    for (size_t i = 0; i < m_remoteKeys.size(); i++)
    {
        const std::string key = std::string(RemoteKeyPrefix).append(std::to_string(NumberOfButtons + i));
        iniWriter.WriteKeyValue(key, m_remoteKeys[i] ? m_remoteKeys[i]->Format() : std::string());
    }
}

bool PushButtonIrModule::TryLoadStoredData(std::string_view key, std::string_view value) noexcept
{
    if (!key.starts_with(RemoteKeyPrefix))
        return false;

    key.remove_prefix(RemoteKeyPrefix.size());
    uint8_t output = 0;
    const auto [end, error] = std::from_chars(key.data(), key.data() + key.size(), output);
    if (error != std::errc() || end != key.data() + key.size())
        return false;

    // Also creates the output when there is no (valid) code, so the filters connected to it can load
    return SetRemoteKey(output, IrCode::TryParse(value));
}

void PushButtonIrModule::WriteTypeDescriptor(IniWriter& iniWriter) const noexcept
{
    std::string outputs;
    for (size_t i = 0; i < m_remoteKeys.size(); i++)
    {
        if (m_remoteKeys[i])
            outputs.append(outputs.empty() ? "" : ",").append(std::to_string(NumberOfButtons + i));
    }

    iniWriter.WriteKeyValue("RemoteKeys", outputs);
}
