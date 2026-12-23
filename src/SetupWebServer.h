#pragma once

#include <Wifi.h>

// The setup page served from the device's own access point while it has no configuration or cannot
// connect to the configured network.
// Reach it at http://192.168.4.1/ after joining that access point.
class SetupWebServer final
{
public:
    SetupWebServer() = delete; // Prevent instantiation of static class

    // `wifi` must have an access point and outlive the server
    static void Start(Wifi& wifi) noexcept;
    static void Stop() noexcept;
};
