#pragma once

#include "IrCodeResult.h"

#include <Module.h>
#include <Modules/PushButtonIrModule.h>

#include <cstdint>
#include <memory>
#include <optional>

// Teaches IR codes to a module with an IR receiver
class IrCodeLearner final
{
public:
    // Learns the next code that the module receives. To call until it no longer returns WaitingForCode: the module stops
    // learning when that takes more than a few seconds. With an output, the code replaces the one of that output.
    IrCodeResult Learn(const std::shared_ptr<Module>& module, std::optional<uint8_t> output = std::nullopt) noexcept;

    void Every100Ms() noexcept;

private:
    static constexpr uint8_t LearningTimeIn100Ms = 5 * 10;

    std::weak_ptr<Module> m_learningModule; // Weak, as it can be forgotten meanwhile
    uint8_t m_timeLeftIn100Ms = 0; // 0 when no module is learning

    static IrCodeResult TryLearn(PushButtonIrModule& module, std::optional<uint8_t> output) noexcept;
    void Stop() noexcept;
};
