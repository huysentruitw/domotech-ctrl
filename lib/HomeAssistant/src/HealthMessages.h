#pragma once

#include "IHealthSource.h"

#include <string>
#include <vector>

namespace HealthMessages
{
    struct Message
    {
        std::string Topic;
        std::string Payload;
    };

    constexpr const char* StateTopic = "domo/health";

    std::vector<Message> BuildDiscovery(const ControllerHealth& health) noexcept;

    std::string BuildState(const ControllerHealth& health) noexcept;
}
