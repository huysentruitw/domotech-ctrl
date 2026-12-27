#pragma once

#include "../Module.h"

#include <memory>
#include <optional>
#include <vector>

class PushButtonTemperatureModule final : public Module
{
public:
    PushButtonTemperatureModule(const Bus& bus, const uint8_t address, const uint8_t numberOfButtons) noexcept;

    static std::unique_ptr<PushButtonTemperatureModule> CreateFromInitialData(const Bus& bus, const uint8_t address, const uint16_t initialData) noexcept;
    uint16_t GenerateInitialData() const noexcept override;

    ProcessResponse Process() noexcept override;

protected:
    void OnStoppedAnswering() noexcept override;
    void OnSettingsChanged() noexcept override;

private:
    const uint8_t m_numberOfButtons;
    bool m_stateInSync = false;
    bool m_hasPressedButtons = false;
    TemperatureValue m_measuredTemperature; // Without the offset

    const std::shared_ptr<Pin>& TemperaturePin() const noexcept { return m_outputPins[m_numberOfButtons]; }

    void SetMeasuredTemperature(TemperatureValue temperature) noexcept;
    void UpdateTemperaturePin() noexcept;

    std::optional<TemperatureValue> TryRequestTemperature(bool forceDataExchange) noexcept;
    DigitalValue MapButtonState(const uint8_t buttonIndex, const uint16_t data) const noexcept;
};
