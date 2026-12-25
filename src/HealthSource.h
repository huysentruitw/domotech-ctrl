#pragma once

#include <IHealthSource.h>
#include <Manager.h>
#include <Wifi.h>

#include "RestartReason.h"

#include "esp_timer.h"

#include <cstdint>
#include <ctime>
#include <optional>
#include <string_view>

// Only used by the Home Assistant task, except for the constructor
class HealthSource final : public IHealthSource
{
public:
    HealthSource(std::string_view firmwareVersion, Manager& manager, const Wifi& wifi) noexcept
        : m_firmwareVersion(firmwareVersion)
        , m_manager(manager)
        , m_wifi(wifi)
    {
    }

    ControllerHealth GetHealth() noexcept override
    {
        const int8_t rssi = m_wifi.GetRssi();

        return {
            .FirmwareVersion = std::string(m_firmwareVersion),
            .ModulesNotAnswering = m_manager.GetModulesNotAnswering(),
            .WifiRssi = rssi > INT8_MIN ? std::optional<int8_t>(rssi) : std::nullopt,
            .StartedAt = GetStartedAt(),
            .LastRestart = DescribeLastRestart(),
        };
    }

private:
    static constexpr time_t EarliestValidTime = 1735689600; // 2025-01-01; the clock starts in 1970 until SNTP sets it

    const std::string_view m_firmwareVersion;
    Manager& m_manager;
    const Wifi& m_wifi;
    std::optional<time_t> m_startedAt;

    std::optional<time_t> GetStartedAt() noexcept
    {
        // Worked out once: small corrections of the clock would otherwise move it all the time
        const time_t now = time(nullptr);
        if (!m_startedAt && now >= EarliestValidTime)
            m_startedAt = now - static_cast<time_t>(esp_timer_get_time() / 1000000);

        return m_startedAt;
    }
};
