#pragma once

#include "../IIrCodeMatcher.h"
#include "../Module.h"

#include <memory>
#include <optional>

// The outputs are the six buttons, followed by one for each IR code that can be learned
class PushButtonIrModule final : public Module
{
public:
    static constexpr uint8_t NumberOfButtons = 6;

    PushButtonIrModule(const Bus& bus, const IIrCodeMatcher& irCodes, const uint8_t address) noexcept;

    static std::unique_ptr<PushButtonIrModule> CreateFromInitialData(const Bus& bus, const IIrCodeMatcher& irCodes, const uint8_t address, const uint16_t initialData) noexcept;
    uint16_t GenerateInitialData() const noexcept override;

    // Null when the module is of another type
    static PushButtonIrModule* TryCast(Module* module) noexcept;

    static constexpr uint8_t GetIrCodeOutput(uint8_t number) noexcept { return NumberOfButtons + number - 1; }

    ProcessResponse Process() noexcept override;

    // The next code that arrives is captured instead of setting an output
    void StartLearning() noexcept;
    void StopLearning() noexcept;
    const std::optional<IrCode>& GetCapturedCode() const noexcept { return m_capturedCode; }

protected:
    void OnStoppedAnswering() noexcept override;

private:
    const IIrCodeMatcher& m_irCodes;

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
