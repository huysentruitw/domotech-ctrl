#pragma once

#include "SystemClock.h"

#include <HomeAssistantBridge.h>
#include <Manager.h>
#include <Wifi.h>

class HealthTask final
{
public:
    HealthTask() = delete;

    static void Start(Manager& manager, const SystemClock& systemClock, const Wifi& wifi, HomeAssistantBridge& homeAssistantBridge) noexcept;
};
