#pragma once

#include "../Module.h"

#include <memory>

class PushButtonIrModule final : public Module
{
public:
    PushButtonIrModule(const Bus& bus, const uint8_t address) noexcept;

    static std::unique_ptr<PushButtonIrModule> CreateFromInitialData(const Bus& bus, const uint8_t address, const uint16_t initialData) noexcept;
    uint16_t GenerateInitialData() const noexcept override;

    ProcessResponse Process() noexcept override;

private:
    bool m_hasPressedButtons = false;

    void SetButtons(const uint16_t data) noexcept;
};
