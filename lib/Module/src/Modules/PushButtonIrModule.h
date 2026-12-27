#pragma once

#include "../IrCode.h"
#include "../Module.h"

#include <array>
#include <memory>
#include <optional>

// The outputs are the six buttons, followed by one for each IR code that can be learned
class PushButtonIrModule final : public Module
{
public:
    static constexpr uint8_t NumberOfButtons = 6;
    static constexpr uint8_t MaxIrCodes = 20; // Do not lower it, filters can be connected to the outputs

    using IrCodes = std::array<std::optional<IrCode>, MaxIrCodes>;

    PushButtonIrModule(const Bus& bus, const uint8_t address) noexcept;

    static std::unique_ptr<PushButtonIrModule> CreateFromInitialData(const Bus& bus, const uint8_t address, const uint16_t initialData) noexcept;
    uint16_t GenerateInitialData() const noexcept override;

    // Null when the module is of another type
    static PushButtonIrModule* TryCast(Module* module) noexcept;

    ProcessResponse Process() noexcept override;

    void WriteStoredData(IniWriter& iniWriter) const noexcept override;
    void LoadStoredData(std::string_view key, std::string_view value) noexcept override;

    // IR codes are identified by their output
    static constexpr bool IsIrCodeOutput(uint8_t output) noexcept { return output >= NumberOfButtons && output < NumberOfButtons + MaxIrCodes; }
    bool HasIrCode(uint8_t output) const noexcept;
    std::optional<uint8_t> FindIrCode(const IrCode& received) const noexcept;
    void SetIrCode(uint8_t output, const std::optional<IrCode>& code) noexcept;

    const IrCodes& GetIrCodes() const noexcept { return m_irCodes; }
    void SetIrCodes(const IrCodes& codes) noexcept { m_irCodes = codes; }

    // Only the first of two codes that match can ever set its output
    bool HasDuplicateIrCodes() const noexcept;

    // The next code that arrives is captured instead of setting an output
    void StartLearning() noexcept;
    void StopLearning() noexcept;
    const std::optional<IrCode>& GetCapturedCode() const noexcept { return m_capturedCode; }

protected:
    void OnStoppedAnswering() noexcept override;

private:
    IrCodes m_irCodes;

    bool m_hasPressedButtons = false;
    bool m_isIrCodeHeld = false;
    std::optional<uint8_t> m_irCodeOutput; // Of the code that is held, when it is a learned one

    bool m_isLearning = false;
    std::optional<IrCode> m_capturedCode;

    void SetButtons(const uint16_t data) noexcept;
    void ProcessIrCode() noexcept;
    bool TryReadIrCode(IrCode& code) const noexcept;
    void ReleaseIrCode() noexcept;
};
