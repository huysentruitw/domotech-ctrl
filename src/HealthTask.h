#pragma once

#include <HomeAssistantBridge.h>
#include <Manager.h>
#include <Wifi.h>

#include <string_view>

class HealthTask final
{
public:
    HealthTask() = delete;

    static void Start(std::string_view firmwareVersion, Manager& manager, const Wifi& wifi, const HomeAssistantBridge& homeAssistantBridge) noexcept;
};
