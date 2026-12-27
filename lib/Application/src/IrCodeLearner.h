#pragma once

#include "IrCodeCollection.h"
#include "IrCodeResult.h"

#include <Module.h>
#include <Modules/PushButtonIrModule.h>

#include <cstdint>
#include <memory>
#include <optional>

// Lets a module with an IR receiver capture a code, and adds it to the collection
class IrCodeLearner final
{
public:
    explicit IrCodeLearner(IrCodeCollection& codes) noexcept;

    // Learns the next code that the module receives. To call until it no longer returns WaitingForCode: the module stops
    // learning when that takes more than a few seconds. With a number, the code replaces the one with that number.
    IrCodeResult Learn(const std::shared_ptr<Module>& module, std::optional<uint8_t> number = std::nullopt) noexcept;

    void Every100Ms() noexcept;

private:
    static constexpr uint8_t LearningTimeIn100Ms = 5 * 10;

    IrCodeCollection& m_codes;
    std::weak_ptr<Module> m_learningModule; // Weak, as it can be forgotten meanwhile
    uint8_t m_timeLeftIn100Ms = 0; // 0 when no module is learning

    IrCodeResult TryLearn(PushButtonIrModule& module, std::optional<uint8_t> number) noexcept;
    void Stop() noexcept;
};
