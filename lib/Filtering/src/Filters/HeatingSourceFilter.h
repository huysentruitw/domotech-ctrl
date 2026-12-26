#pragma once

#include <IPinObserver.h>

#include "Filter.h"

#include <cstdint>

class HeatingSourceFilter final : public Filter, private IPinObserver
{
public:
    static constexpr size_t NumberOfDemandInputs = 6;

    HeatingSourceFilter(std::string_view id = {}) noexcept;

    void Every100Ms() noexcept override;
    void OnPowerLost() noexcept override;

    bool IsBoilerOn() const noexcept;
    bool IsPumpOn() const noexcept;

private:
    uint32_t m_demandDurationIn100Ms = 0;
    uint32_t m_overrunLeftIn100Ms = 0;
    bool m_startOverrun = true;

    void OnPinStateChanged(const Pin& pin) noexcept override;
    void Update(bool timePassed) noexcept;
    bool HasDemand() const noexcept;

    const std::shared_ptr<Pin>& BoilerOutputPin() const noexcept { return m_outputPins[0]; }
    const std::shared_ptr<Pin>& PumpOutputPin() const noexcept { return m_outputPins[1]; }
};
