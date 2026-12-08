#pragma once

#include <Wifi.h>

// The setup page served from the device's own access point while it has no working configuration.
// Reach it at http://192.168.4.1/ after joining that access point.
class SetupWebServer final
{
public:
    SetupWebServer() = delete; // Prevent instantiation of static class

    // `wifi` must be in access point mode and outlive the server
    static void Start(Wifi& wifi) noexcept;
};
