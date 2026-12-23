#pragma once

#include "../OutputModule.h"

#include <memory>
#include <vector>

class DimmerModule final : public OutputModule
{
public:
    DimmerModule(const Bus& bus, const uint8_t address, const uint8_t numberOfChannels) noexcept;

    static std::unique_ptr<DimmerModule> CreateFromInitialData(const Bus& bus, const uint8_t address, const uint16_t initialData) noexcept;
    uint16_t GenerateInitialData() const noexcept override;

private:
    const uint8_t m_numberOfChannels;

    ProcessResponse Poll() noexcept override;
    bool SendOutput(uint8_t index, const Pin& pin) const noexcept override;
};
