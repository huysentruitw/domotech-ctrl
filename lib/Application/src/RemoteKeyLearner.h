#pragma once

#include "ModuleCollection.h"
#include "RemoteKeyResult.h"

#include <cstdint>
#include <optional>

// Learns and forgets the keys of a remote control, on the modules with an IR receiver
class RemoteKeyLearner final
{
public:
    explicit RemoteKeyLearner(ModuleCollection& modules) noexcept;

    // Learns the next key that is pressed. To call until it no longer returns WaitingForKey: the module stops learning
    // when that takes more than a few seconds. With an output, the key replaces the one of that output.
    RemoteKeyResult Learn(uint8_t address, std::optional<uint8_t> output = std::nullopt) noexcept;
    RemoteKeyStatus Forget(uint8_t address, uint8_t output) noexcept;

    void Every100Ms() noexcept;

private:
    static constexpr uint8_t LearningTimeIn100Ms = 5 * 10;

    ModuleCollection& m_modules;
    uint8_t m_address = 0; // Of the module that is learning
    uint8_t m_timeLeftIn100Ms = 0; // 0 when no module is learning

    RemoteKeyResult TryLearn(uint8_t address, std::optional<uint8_t> output) noexcept;
    void Stop() noexcept;
};
