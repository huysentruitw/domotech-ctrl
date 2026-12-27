#pragma once

#include "../IrCode.h"
#include "../Module.h"

#include <memory>
#include <optional>
#include <vector>

// The outputs are the six buttons, followed by one for each key of a remote control that it learned
class PushButtonIrModule final : public Module
{
public:
    static constexpr uint8_t NumberOfButtons = 6;
    static constexpr uint8_t MaxRemoteKeys = 20;

    PushButtonIrModule(const Bus& bus, const uint8_t address) noexcept;

    static std::unique_ptr<PushButtonIrModule> CreateFromInitialData(const Bus& bus, const uint8_t address, const uint16_t initialData) noexcept;
    uint16_t GenerateInitialData() const noexcept override;

    // Null when the module is of another type
    static PushButtonIrModule* TryCast(Module* module) noexcept;

    ProcessResponse Process() noexcept override;

    void WriteStoredData(IniWriter& iniWriter) const noexcept override;
    bool TryLoadStoredData(std::string_view key, std::string_view value) noexcept override;

    // The next code that arrives is captured instead of pressing a key
    void StartLearning() noexcept;
    void StopLearning() noexcept;
    const std::optional<IrCode>& GetCapturedCode() const noexcept { return m_capturedCode; }

    // By index of the output. Without a code, the output stays, so that the ones after it keep their index
    bool HasRemoteKey(uint8_t output) const noexcept;
    const std::optional<IrCode>& GetRemoteKey(uint8_t output) const noexcept;
    bool SetRemoteKey(uint8_t output, const std::optional<IrCode>& code) noexcept;
    void RemoveUnusedOutputs() noexcept;

    std::optional<uint8_t> FindRemoteKey(const IrCode& code) const noexcept;
    std::optional<uint8_t> FindFreeOutput() const noexcept;

protected:
    void WriteTypeDescriptor(IniWriter& iniWriter) const noexcept override;
    void OnStoppedAnswering() noexcept override;

private:
    std::vector<std::optional<IrCode>> m_remoteKeys;

    bool m_hasPressedButtons = false;
    bool m_isRemoteKeyHeld = false;
    std::optional<uint8_t> m_pressedOutput;

    bool m_isLearning = false;
    std::optional<IrCode> m_capturedCode;

    void SetButtons(const uint16_t data) noexcept;
    void ProcessIrCode() noexcept;
    bool TryReadIrCode(IrCode& code) const noexcept;
    bool CanBeRemoteKey(const IrCode& start) const noexcept;
    void ReleaseRemoteKey() noexcept;
};
