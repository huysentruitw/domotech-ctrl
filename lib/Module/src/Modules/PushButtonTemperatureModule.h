#pragma once

#include "../Module.h"

#include <memory>
#include <optional>
#include <vector>

class PushButtonTemperatureModule final : public Module
{
public:
    // Long enough to ride out bus trouble, short enough to not keep heating on an old temperature
    static constexpr uint16_t TemperatureTimeoutIn100Ms = 5 * 60 * 10;

    PushButtonTemperatureModule(const Bus& bus, const uint8_t address, const uint8_t numberOfButtons) noexcept;

    static std::unique_ptr<PushButtonTemperatureModule> CreateFromInitialData(const Bus& bus, const uint8_t address, const uint16_t initialData) noexcept;
    uint16_t GenerateInitialData() const noexcept override;

    ProcessResponse Process() noexcept override;
    void Every100Ms() noexcept override;

private:
    const uint8_t m_numberOfButtons;
    bool m_stateInSync = false;
    bool m_hasPressedButtons = false;
    bool m_isAnswering = true;
    uint16_t m_timeNotAnsweringIn100Ms = 0;

    const std::shared_ptr<Pin>& TemperaturePin() const noexcept { return m_outputPins[m_numberOfButtons]; }

    std::optional<TemperatureValue> TryRequestTemperature() noexcept;
    DigitalValue MapButtonState(const uint8_t buttonIndex, const uint16_t data) const noexcept;
};
