#pragma once

#include "SystemClock.h"

#include <ApiPassword.h>
#include <HomeAssistantBridge.h>
#include <IStorage.h>
#include <Manager.h>
#include <ScanHistory.h>
#include <Wifi.h>

#include <string_view>

class WebServer final
{
public:
    WebServer() = delete; // Prevent instantiation of static class

    static bool Start(std::string_view version, IStorage& storage, Manager& manager, SystemClock& systemClock, Wifi& wifi, const HomeAssistantBridge& homeAssistantBridge, ApiPassword& apiPassword, const ScanHistory& scanHistory) noexcept;

private:
    std::string_view m_version;
    IStorage& m_storage;
};
