#pragma once

#include <IPinObserver.h>

#include "Filter.h"
#include "IFilterStateStore.h"

#include <cstdint>
#include <memory>
#include <optional>

enum class ClimateMode : uint8_t
{
    Off,
    Heat,
};

enum class ClimatePreset : uint8_t
{
    Day,
    Night,
};

class ClimateFilter final : public Filter, private IPinObserver
{
public:
    static constexpr float FrostProtectionTemperature = 7.0f;
    static constexpr float MinTemperature = 5.0f;
    static constexpr float MaxTemperature = 30.0f;

    static constexpr float Hysteresis = 0.5f;

    static constexpr uint16_t MinimumSwitchIntervalIn100Ms = 3 * 60 * 10;

    ClimateFilter(std::string_view id = {}, IFilterStateStore* stateStore = nullptr) noexcept;

    void Every100Ms() noexcept override;

    ClimateMode GetMode() const noexcept;
    ClimatePreset GetPreset() const noexcept;
    float GetTargetTemperature() const noexcept;
    std::optional<float> GetCurrentTemperature() const noexcept;
    bool IsHeating() const noexcept;

    void SetMode(ClimateMode mode) noexcept;
    void SetPreset(ClimatePreset preset) noexcept;
    void SetTargetTemperature(float temperature) noexcept;

    std::weak_ptr<Pin> GetStateChangedPin() const noexcept;
    std::weak_ptr<Pin> GetValveOutputPin() const noexcept { return ValveOutputPin(); }

private:
    IFilterStateStore* const m_stateStore;
    ClimateMode m_mode = ClimateMode::Heat;
    ClimatePreset m_preset = ClimatePreset::Day;
    std::optional<float> m_overrideTemperature;
    std::optional<float> m_currentTemperature;
    uint16_t m_timeSinceSwitchIn100Ms = MinimumSwitchIntervalIn100Ms;
    const std::shared_ptr<Pin> m_stateChangedPin;

    void OnPinStateChanged(const Pin& pin) noexcept override;

    void Regulate() noexcept;
    void OnCommand() noexcept;
    void NotifyStateChanged() noexcept;
    void LoadState() noexcept;
    void SaveState() const noexcept;

    const std::shared_ptr<Pin>& TemperatureInputPin() const noexcept { return m_inputPins[0]; }
    const std::shared_ptr<Pin>& DayInputPin() const noexcept { return m_inputPins[1]; }
    const std::shared_ptr<Pin>& NightInputPin() const noexcept { return m_inputPins[2]; }
    const std::shared_ptr<Pin>& OffInputPin() const noexcept { return m_inputPins[3]; }
    const std::shared_ptr<Pin>& ValveOutputPin() const noexcept { return m_outputPins[0]; }
};
