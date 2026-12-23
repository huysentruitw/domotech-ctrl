#include "SetupWebServer.h"

#include "KeyVault.h"

#include <FormDecoder.h>
#include <WifiNetworkList.h>

#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <cstdio>
#include <cstring>

namespace
{
    // The whole stylesheet. It leans on browser defaults (color-scheme gives a dark mode, accent-color
    // themes the checkbox) to stay small in flash, and is inlined because a client of the setup
    // access point has no internet to fetch one from.
    constexpr char PageHead[] =
        "<!DOCTYPE html><html lang='en'><head><meta charset='utf-8'>"
        "<meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<title>Domotech CTRL setup</title><style>"
        ":root{color-scheme:light dark;accent-color:#0a7;font:16px/1.5 system-ui,sans-serif}"
        "body{max-width:26rem;margin:2rem auto;padding:0 1rem}"
        "h1{font-size:1.5rem;margin:0}"
        "p{margin:.25rem 0 1.5rem;opacity:.7}"
        "fieldset{border:1px solid #8885;border-radius:.5rem;margin:0 0 1rem;padding:0 1rem 1rem}"
        "legend{font-weight:600;padding:0 .25rem}"
        "label{display:block;margin-top:.75rem;font-size:.9rem}"
        "input,button{box-sizing:border-box;width:100%;margin-top:.25rem;padding:.55rem .7rem;"
        "font:inherit;border:1px solid #8888;border-radius:.375rem}"
        ".c{display:flex;gap:.5rem;align-items:center;margin:0 0 1rem}"
        ".c input{width:auto;margin:0}"
        "button{background:#0a7;color:#fff;border:0;font-weight:600;cursor:pointer}"
        "button:hover{filter:brightness(1.1)}"
        ".l{max-height:15rem;overflow:auto;margin-top:.75rem}"
        ".n{display:flex;justify-content:space-between;gap:.5rem;margin:0 0 .4rem;background:none;color:inherit;"
        "border:1px solid #8885;font-weight:400;text-align:left;overflow-wrap:anywhere}"
        ".n span{white-space:nowrap}"
        ".b{display:inline-flex;align-items:end;gap:2px;height:.9em;margin-right:.3rem}"
        ".b b{width:3px;height:40%;background:currentColor}"
        ".b b+b{height:60%}.b b+b+b{height:80%}.b b+b+b+b{height:100%}"
        ".b .o{opacity:.25}"
        "a{color:#0a7;font-size:.9rem}"
        "</style></head><body><h1>Domotech CTRL</h1>";

    constexpr char PageTail[] = "</body></html>";

    Wifi* s_wifi = nullptr;
    httpd_handle_t s_server = nullptr;
    WifiNetworkList s_networks; // Last scan; only touched by the server task once the server runs

    void SetHtmlHeaders(httpd_req_t* req)
    {
        httpd_resp_set_hdr(req, "Connection", "close");
        httpd_resp_set_hdr(req, "Cache-Control", "no-store"); // The setup page carries the stored settings
        httpd_resp_set_type(req, "text/html");
    }

    bool SendChunk(httpd_req_t* req, const char* text, size_t length)
    {
        return length == 0 || httpd_resp_send_chunk(req, text, length) == ESP_OK;
    }

    bool SendChunk(httpd_req_t* req, const char* text)
    {
        return SendChunk(req, text, strlen(text));
    }

    // Sends `value` with the characters that could close an attribute or open a tag replaced by entities
    bool SendEscaped(httpd_req_t* req, const char* value)
    {
        const char* pending = value;
        for (const char* p = value; *p; ++p)
        {
            const char* entity;
            switch (*p)
            {
                case '&':  entity = "&amp;";  break;
                case '<':  entity = "&lt;";   break;
                case '>':  entity = "&gt;";   break;
                case '"':  entity = "&quot;"; break;
                case '\'': entity = "&#39;";  break;
                default:   continue;
            }

            if (!SendChunk(req, pending, p - pending) || !SendChunk(req, entity))
                return false;

            pending = p + 1;
        }

        return SendChunk(req, pending);
    }

    // Sends a labelled input. `size` is the size of the buffer the value is stored in,
    // so the browser stops at what the device can store.
    bool SendField(httpd_req_t* req, const char* label, const char* name, const char* value, size_t size, const char* attributes)
    {
        char html[192];
        snprintf(html, sizeof(html), "<label>%s<input name='%s' maxlength='%u' %s value='",
            label, name, (unsigned)(size - 1), attributes);

        return SendChunk(req, html)
            && SendEscaped(req, value)
            && SendChunk(req, "'></label>");
    }

    // Sends the scanned networks as buttons that fill in the network name; typing one stays possible for hidden networks
    bool SendNetworks(httpd_req_t* req)
    {
        if (s_networks.Count() == 0)
            return SendChunk(req, "<i>No networks found</i>");

        for (const WifiNetwork& network : s_networks)
        {
            // Four signal bars, the ones the signal does not reach dimmed
            const int quality = Wifi::RssiToQuality(network.Rssi);
            const int lit = quality >= 75 ? 4 : quality >= 50 ? 3 : quality >= 25 ? 2 : 1;

            char signal[128] = "<span><i class='b'>"; // 102 bytes at most
            for (int bar = 0; bar < 4; ++bar)
                strcat(signal, bar < lit ? "<b></b>" : "<b class='o'></b>");
            strcat(signal, network.Secured ? "</i>🔒</span></button>" : "</i></span></button>");

            const bool sent =
                   SendChunk(req, "<button type='button' class='n' onclick=\"this.form.wifi_ssid.value=this.value;this.form.wifi_pass.focus()\" value='")
                && SendEscaped(req, network.Ssid)
                && SendChunk(req, "'>")
                && SendEscaped(req, network.Ssid)
                && SendChunk(req, signal);

            if (!sent)
                return false;
        }

        return true;
    }

    // The page does not show the stored passwords, as anyone can join the access point; an empty field keeps them.
    // Only for the same network and the same broker account: another network may have no password, and a stored
    // password must not be sent to a broker someone else fills in.
    void KeepStoredPasswords(Secrets& secrets)
    {
        Secrets stored = {};
        if (!KeyVault::LoadSecrets(stored))
            return;

        if (secrets.WifiPass[0] == '\0' && strcmp(secrets.WifiSsid, stored.WifiSsid) == 0)
            strcpy(secrets.WifiPass, stored.WifiPass);

        if (secrets.HaMqttPass[0] == '\0'
            && strcmp(secrets.HaMqttUri, stored.HaMqttUri) == 0
            && strcmp(secrets.HaMqttUser, stored.HaMqttUser) == 0)
            strcpy(secrets.HaMqttPass, stored.HaMqttPass);
    }

    void Reboot(void*)
    {
        vTaskDelay(pdMS_TO_TICKS(1000)); // Let the response reach the browser first
        esp_restart();
    }
}

esp_err_t setup_handler(httpd_req_t *req)
{
    Secrets secrets = {};
    if (!KeyVault::LoadSecrets(secrets))
        memset(&secrets, 0, sizeof(secrets));

    #define PLAIN_TEXT "autocomplete='off' autocapitalize='off' spellcheck='false'"
    #define PASSWORD "class='pw' type='password' autocomplete='off'"
    constexpr char Password[] = PASSWORD;
    constexpr char StoredPassword[] = PASSWORD " placeholder='Leave empty to keep it'";

    SetHtmlHeaders(req);

    const bool sent =
           SendChunk(req, PageHead)
        && SendChunk(req, "<p>Device setup</p><form method='post' action='/'><fieldset><legend>Wi-Fi</legend><div class='l'>")
        && SendNetworks(req)
        && SendChunk(req, "</div><a href='/scan' onclick=\"this.textContent='Scanning…'\">Scan again</a>")
        && SendField(req, "Network name (SSID)", "wifi_ssid", secrets.WifiSsid, sizeof(secrets.WifiSsid),
            "required placeholder='Pick one above, or type a hidden one' " PLAIN_TEXT)
        && SendField(req, "Password", "wifi_pass", "", sizeof(secrets.WifiPass), secrets.WifiPass[0] ? StoredPassword : Password)
        && SendChunk(req, "</fieldset><fieldset><legend>Home Assistant MQTT</legend>")
        && SendField(req, "Broker URI", "ha_mqtt_uri", secrets.HaMqttUri, sizeof(secrets.HaMqttUri),
            "type='url' placeholder='mqtt://homeassistant.local:1883' autocomplete='off'")
        && SendField(req, "Username", "ha_mqtt_user", secrets.HaMqttUser, sizeof(secrets.HaMqttUser), PLAIN_TEXT)
        && SendField(req, "Password", "ha_mqtt_pass", "", sizeof(secrets.HaMqttPass), secrets.HaMqttPass[0] ? StoredPassword : Password)
        && SendChunk(req,
            "</fieldset><label class='c'><input type='checkbox' "
            "onchange=\"document.querySelectorAll('.pw').forEach(e=>e.type=this.checked?'text':'password')\">"
            "Show passwords</label><button>Save and reboot</button></form>")
        && SendChunk(req, PageTail);

    #undef PASSWORD
    #undef PLAIN_TEXT

    httpd_resp_send_chunk(req, nullptr, 0);
    return sent ? ESP_OK : ESP_FAIL;
}

esp_err_t setup_post_handler(httpd_req_t *req)
{
    char buffer[512];
    const size_t total = req->content_len;

    if (total >= sizeof(buffer))
    {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Body too large");
        return ESP_FAIL;
    }

    // httpd_req_recv may return fewer bytes than requested, so keep reading until the whole body is in
    size_t received = 0;
    while (received < total)
    {
        const int ret = httpd_req_recv(req, buffer + received, total - received);
        if (ret == HTTPD_SOCK_ERR_TIMEOUT)
            continue;

        if (ret <= 0)
        {
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Failed to read body");
            return ESP_FAIL;
        }

        received += ret;
    }

    const std::string_view body(buffer, received);

    Secrets secrets = {};
    const bool valid =
           FormDecoder::TryGetValue(body, "wifi_ssid", secrets.WifiSsid, sizeof(secrets.WifiSsid))
        && FormDecoder::TryGetValue(body, "wifi_pass", secrets.WifiPass, sizeof(secrets.WifiPass))
        && FormDecoder::TryGetValue(body, "ha_mqtt_uri", secrets.HaMqttUri, sizeof(secrets.HaMqttUri))
        && FormDecoder::TryGetValue(body, "ha_mqtt_user", secrets.HaMqttUser, sizeof(secrets.HaMqttUser))
        && FormDecoder::TryGetValue(body, "ha_mqtt_pass", secrets.HaMqttPass, sizeof(secrets.HaMqttPass));

    if (!valid)
    {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Missing or too long field");
        return ESP_FAIL;
    }

    KeepStoredPasswords(secrets);

    ESP_LOGI("WEB", "Received configuration for SSID '%s'", secrets.WifiSsid);

    if (!KeyVault::SaveSecrets(secrets))
    {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to store configuration");
        return ESP_FAIL;
    }

    SetHtmlHeaders(req);

    const bool sent =
           SendChunk(req, PageHead)
        && SendChunk(req, "<p>Configuration saved</p><fieldset><legend>Rebooting</legend>The device restarts and joins <b>")
        && SendEscaped(req, secrets.WifiSsid)
        && SendChunk(req, "</b>. Reconnect this phone or computer to that network to reach it.</fieldset>")
        && SendChunk(req, PageTail);

    httpd_resp_send_chunk(req, nullptr, 0);

    // Without a restart the device stays in access point mode and never applies the new configuration
    xTaskCreate(Reboot, "REBOOT", 2048, nullptr, 5, nullptr);

    return sent ? ESP_OK : ESP_FAIL;
}

esp_err_t scan_handler(httpd_req_t *req)
{
    if (!s_wifi->Scan(s_networks))
        ESP_LOGW("WEB", "Wi-Fi scan failed");

    // Back to the page, so reloading it does not scan again
    httpd_resp_set_status(req, "303 See Other");
    httpd_resp_set_hdr(req, "Location", "/");
    httpd_resp_set_hdr(req, "Connection", "close");
    httpd_resp_send(req, nullptr, 0);
    return ESP_OK;
}

void SetupWebServer::Start(Wifi& wifi) noexcept
{
    s_wifi = &wifi;

    // Scan before anyone joins: a scan leaves the access point's channel for a moment
    if (!wifi.Scan(s_networks))
        ESP_LOGW("WEB", "Wi-Fi scan failed");

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();

    config.stack_size = 8192;

    if (httpd_start(&s_server, &config) == ESP_OK)
    {
        httpd_uri_t setup_uri =
        {
            .uri       = "/",
            .method    = HTTP_GET,
            .handler   = setup_handler,
            .user_ctx  = NULL,
        };
        httpd_register_uri_handler(s_server, &setup_uri);

        httpd_uri_t setup_post_uri =
        {
            .uri       = "/",
            .method    = HTTP_POST,
            .handler   = setup_post_handler,
            .user_ctx  = NULL,
        };
        httpd_register_uri_handler(s_server, &setup_post_uri);

        httpd_uri_t scan_uri =
        {
            .uri       = "/scan",
            .method    = HTTP_GET,
            .handler   = scan_handler,
            .user_ctx  = NULL,
        };
        httpd_register_uri_handler(s_server, &scan_uri);
    }
}

void SetupWebServer::Stop() noexcept
{
    if (!s_server)
        return;

    httpd_stop(s_server); // Waits for a request that is being handled
    s_server = nullptr;
}
