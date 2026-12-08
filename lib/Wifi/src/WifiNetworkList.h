#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

struct WifiNetwork
{
    char Ssid[33]; // Up to 32 bytes and a terminating NUL
    int8_t Rssi;
    bool Secured;
};

// The networks found by a scan: one entry per name, strongest signal first,
// keeping the strongest ones when there are more than fit.
class WifiNetworkList final
{
public:
    static constexpr size_t Capacity = 16;

    void Clear() noexcept { m_count = 0; }

    // Adds a scan result. Hidden networks (empty name) are skipped, and a name seen before
    // keeps the details of its strongest access point.
    void Add(std::string_view ssid, int8_t rssi, bool secured) noexcept;

    size_t Count() const noexcept { return m_count; }
    const WifiNetwork* begin() const noexcept { return m_items; }
    const WifiNetwork* end() const noexcept { return m_items + m_count; }

private:
    WifiNetwork m_items[Capacity] = {};
    size_t m_count = 0;

    void RemoveAt(size_t index) noexcept;
};
