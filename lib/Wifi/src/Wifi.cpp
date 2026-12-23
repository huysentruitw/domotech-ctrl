#ifndef NATIVE_BUILD

#include "Wifi.h"

#include "esp_log.h"
#include "esp_wifi.h"

#include <algorithm>

// A network name of the maximum length fills the whole field, without a terminating NUL
static uint8_t CopySsid(std::string_view ssid, uint8_t (&out)[32]) noexcept
{
    const size_t length = std::min(ssid.length(), sizeof(out));
    std::copy_n(ssid.data(), length, out);
    return (uint8_t)length;
}

Wifi::Wifi() noexcept
    : m_eventGroup(xEventGroupCreate())
    , m_mode(WifiMode::Off)
{
}

void Wifi::Init() noexcept
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_NULL));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &Wifi::EventHandler, this));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &Wifi::EventHandler, this));

    esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();
}

bool Wifi::SwitchToStationMode(std::string_view ssid, std::string_view password, TickType_t timeoutTicks) noexcept
{
    if (m_mode == WifiMode::Station)
        return true;

    SwitchOff();

    xEventGroupClearBits(m_eventGroup, WIFI_CONNECTED_BIT);

    wifi_config_t config = {};
    CopySsid(ssid, config.sta.ssid);
    snprintf((char*)config.sta.password, sizeof(config.sta.password), "%.*s", (int)password.length(), password.data());

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &config));
    ESP_ERROR_CHECK(esp_wifi_start());

    m_mode = WifiMode::Station;

    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_ERROR_CHECK(esp_wifi_set_max_tx_power(78));

    EventBits_t bits = xEventGroupWaitBits(m_eventGroup, WIFI_CONNECTED_BIT, pdFALSE, pdTRUE, timeoutTicks);

    if ((bits & WIFI_CONNECTED_BIT) == 0)
    {
        ESP_LOGW("WIFI", "WiFi STA timeout while connecting to %.*s", (int)ssid.length(), ssid.data());
        return false;
    }

    ESP_LOGI("WIFI", "WiFi STA connected to %.*s", (int)ssid.length(), ssid.data());
    return true;            
}

bool Wifi::SwitchToAccessPointMode(std::string_view ssid, std::string_view password) noexcept
{
    if (m_mode == WifiMode::AccessPoint)
        return true;

    SwitchOff();

    wifi_config_t config = {};
    config.ap.ssid_len = CopySsid(ssid, config.ap.ssid);
    snprintf((char*)config.ap.password, sizeof(config.ap.password), "%.*s", (int)password.length(), password.data());
    config.ap.channel = 6;
    config.ap.max_connection = 4;
    config.ap.authmode = WIFI_AUTH_WPA2_PSK;

    // The station interface stays up, unconnected, so Scan can list the networks in range.
    // The mode is set before starting, so OnEvent sees it and does not connect that interface.
    m_mode = WifiMode::AccessPoint;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI("WIFI", "AP started, SSID: %.*s", (int)ssid.length(), ssid.data());
    return true;
}

bool Wifi::Scan(WifiNetworkList& networks) noexcept
{
    if (m_mode != WifiMode::AccessPoint)
        return false;

    const wifi_scan_config_t scanConfig = {}; // Active scan of all channels, hidden networks left out
    if (esp_wifi_scan_start(&scanConfig, true) != ESP_OK)
        return false;

    uint16_t count = 0;
    esp_wifi_scan_get_ap_num(&count);

    networks.Clear();

    // One record at a time, so the results never need a buffer for all of them
    wifi_ap_record_t record;
    while (count-- > 0 && esp_wifi_scan_get_ap_record(&record) == ESP_OK)
    {
        const bool secured = record.authmode != WIFI_AUTH_OPEN && record.authmode != WIFI_AUTH_OWE;
        networks.Add((const char*)record.ssid, record.rssi, secured);
    }

    esp_wifi_clear_ap_list();
    return true;
}

void Wifi::SwitchOff() noexcept
{
    if (m_mode == WifiMode::Off)
        return;
    
    if (m_mode == WifiMode::Station)
        ESP_ERROR_CHECK(esp_wifi_disconnect());

    ESP_ERROR_CHECK(esp_wifi_stop());
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_NULL));
    m_mode = WifiMode::Off;
}

int8_t Wifi::GetRssi() const noexcept
{
    if (m_mode == WifiMode::Station)
    {
        wifi_ap_record_t apInfo;
        if (esp_wifi_sta_get_ap_info(&apInfo) == ESP_OK)
            return apInfo.rssi;
    }

    return INT8_MIN;
}

int8_t Wifi::RssiToQuality(int8_t rssi) noexcept
{
    if (rssi <= -100)
        return 0;
    
    if (rssi >= -50)
        return 100;

    // rssi = ]-100, -50[
    return 2 * (rssi + 100);
}

void Wifi::EventHandler(void* arg, esp_event_base_t event_base, int32_t event_id, void* event_data) noexcept
{
    auto wifi = static_cast<Wifi*>(arg);
    wifi->OnEvent(event_base, event_id);
}

void Wifi::OnEvent(esp_event_base_t eventBase, int32_t eventId) noexcept
{
    if (eventBase == WIFI_EVENT && eventId == WIFI_EVENT_STA_START)
    {
        if (m_mode != WifiMode::AccessPoint) // There the station interface only scans
            ESP_ERROR_CHECK(esp_wifi_connect());
    }
    else if (eventBase == WIFI_EVENT && eventId == WIFI_EVENT_STA_DISCONNECTED)
    {
        if (m_mode == WifiMode::Station)
            esp_wifi_connect();
    }
    else if (eventBase == IP_EVENT && eventId == IP_EVENT_STA_GOT_IP)
    {
        xEventGroupSetBits(m_eventGroup, WIFI_CONNECTED_BIT);
    }
}

#endif
