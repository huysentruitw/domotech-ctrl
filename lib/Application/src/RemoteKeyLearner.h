#pragma once

#include "RemoteKeyResult.h"

#include <FunctionRef.h>
#include <Module.h>
#include <Modules/PushButtonIrModule.h>

#include <cstdint>
#include <memory>
#include <optional>

// Learns and forgets the keys of a remote control, on a module with an IR receiver
class RemoteKeyLearner final
{
public:
    // Stores the module with its changed keys. When it returns false, the change is undone.
    using SaveFn = FunctionRef<bool()>;

    // Learns the next key that is pressed. To call until it no longer returns WaitingForKey: the module stops learning
    // when that takes more than a few seconds. With an output, the key replaces the one of that output.
    RemoteKeyResult Learn(const std::shared_ptr<Module>& module, std::optional<uint8_t> output, SaveFn save) noexcept;
    RemoteKeyStatus Forget(Module& module, uint8_t output, SaveFn save) noexcept;

    void Every100Ms() noexcept;

private:
    static constexpr uint8_t LearningTimeIn100Ms = 5 * 10;

    std::weak_ptr<Module> m_learningModule; // Weak, as it can be forgotten meanwhile
    uint8_t m_timeLeftIn100Ms = 0; // 0 when no module is learning

    static RemoteKeyResult TryLearn(PushButtonIrModule& module, std::optional<uint8_t> output, SaveFn save) noexcept;
    void Stop() noexcept;
};
