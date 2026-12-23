#pragma once

#ifndef NATIVE_BUILD

#include "WifiNetworkList.h"

#include "esp_event.h"

#include <atomic>
#include <string_view>

#define WIFI_CONNECTED_BIT BIT0

enum class WifiMode : uint8_t
{
    Off,
    Station,
    AccessPoint,
    StationWithAccessPoint,
};

class Wifi final
{
public:
    Wifi() noexcept;

    void Init() noexcept;

    // Connects in the background and reconnects when the connection gets lost
    void SwitchToStationMode(std::string_view ssid, std::string_view password) noexcept;
    bool WaitUntilConnected(TickType_t timeoutTicks) noexcept;

    bool SwitchToAccessPointMode(std::string_view ssid, std::string_view password) noexcept;
    void SwitchOff() noexcept;

    // Adds an access point to station mode. An attempt to connect takes the radio away from the access point for a
    // moment, so the station no longer retries by itself: call Reconnect now and then.
    bool OpenAccessPoint(std::string_view ssid, std::string_view password) noexcept;
    void CloseAccessPoint() noexcept;
    void Reconnect() noexcept;
    bool HasAccessPointClients() const noexcept;

    // Fills `networks` with the networks in range. Works with an access point only, which keeps the station
    // interface up for this; blocks for the ~2 seconds a scan of all channels takes.
    bool Scan(WifiNetworkList& networks) noexcept;

    int8_t GetRssi() const noexcept;
    static int8_t RssiToQuality(int8_t rssi) noexcept;

private:
    const EventGroupHandle_t m_eventGroup;
    std::atomic<WifiMode> m_mode; // Also read by the event task
    std::atomic<bool> m_isScanning = false;

    static void EventHandler(void* arg, esp_event_base_t event_base, int32_t event_id, void* event_data) noexcept;
    void OnEvent(esp_event_base_t eventBase, int32_t eventId) noexcept;
};

#endif