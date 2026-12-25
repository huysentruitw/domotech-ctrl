#pragma once

#include <string>
#include <string_view>

namespace Availability
{
    constexpr const char* Topic = "domo/status";
    constexpr const char* Online = "online";
    constexpr const char* Offline = "offline";

    inline std::string BuildDeviceTopic(std::string_view id) noexcept
    {
        return std::string("domo/dev/").append(id).append("/availability");
    }
}
