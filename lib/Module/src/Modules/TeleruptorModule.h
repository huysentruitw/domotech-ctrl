#pragma once

#include "../OutputModule.h"

#include <memory>
#include <vector>

class TeleruptorModule final : public OutputModule
{
public:
    TeleruptorModule(const Bus& bus, const uint8_t address, const uint8_t numberOfTeleruptors) noexcept;

    static std::unique_ptr<TeleruptorModule> CreateFromInitialData(const Bus& bus, const uint8_t address, const uint16_t initialData) noexcept;
    uint16_t GenerateInitialData() const noexcept override;

private:
    const uint8_t m_numberOfTeleruptors;
    bool m_feedbackStateInSync = false;

    ProcessResponse Poll() noexcept override;
    bool SendOutput(uint8_t index, const Pin& pin) const noexcept override;
};
