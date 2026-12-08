#include "WifiNetworkList.h"

#include <cstring>

void WifiNetworkList::Add(std::string_view ssid, int8_t rssi, bool secured) noexcept
{
    if (ssid.empty() || ssid.length() >= sizeof(WifiNetwork::Ssid))
        return;

    for (size_t i = 0; i < m_count; ++i)
    {
        if (ssid != m_items[i].Ssid)
            continue;

        if (rssi <= m_items[i].Rssi)
            return;

        RemoveAt(i); // Inserted again below at the place its stronger signal earns
        break;
    }

    size_t index = 0;
    while (index < m_count && m_items[index].Rssi >= rssi)
        ++index;

    if (index == Capacity)
        return; // Weaker than every network kept

    if (m_count == Capacity)
        --m_count; // Make room by dropping the weakest

    memmove(m_items + index + 1, m_items + index, (m_count - index) * sizeof(WifiNetwork));
    ++m_count;

    WifiNetwork& network = m_items[index];
    memcpy(network.Ssid, ssid.data(), ssid.length());
    network.Ssid[ssid.length()] = '\0';
    network.Rssi = rssi;
    network.Secured = secured;
}

void WifiNetworkList::RemoveAt(size_t index) noexcept
{
    memmove(m_items + index, m_items + index + 1, (m_count - index - 1) * sizeof(WifiNetwork));
    --m_count;
}
