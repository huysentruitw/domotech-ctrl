#pragma once

#include <cstdint>
#include <ctime>
#include <optional>
#include <string>
#include <vector>

struct ControllerHealth
{
    std::string FirmwareVersion;
    std::vector<std::string> ModulesNotAnswering;
    std::optional<int8_t> WifiRssi;   // In dBm
    std::optional<time_t> StartedAt;  // Unknown until the clock is set
    std::string LastRestart;
};

class IHealthSource
{
public:
    virtual ~IHealthSource() noexcept = default;

    virtual ControllerHealth GetHealth() noexcept = 0;
};
