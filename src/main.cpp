#include <HomeAssistantBridge.h>
#include <LittleFsStorage.h>
#include <Manager.h>
#include <Wifi.h>

#include "KeyVault.h"
#include "SetupWebServer.h"
#include "SystemClock.h"
#include "WebServer.h"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "nvs_flash.h"

#include <freertos/timers.h>

#define VERSION "1.0"
#define POSIX_TIMEZONE "CET-1CEST,M3.5.0/2,M10.5.0/3" // Belgium

LittleFsStorage storage;
Wifi wifi;
HomeAssistantBridge homeAssistantBridge;
Manager manager(storage, homeAssistantBridge);
SystemClock systemClock(POSIX_TIMEZONE);

void ProcessTask(void *arg)
{
    while (true)
    {
        manager.ProcessNext();
        vTaskDelay(1);
    }

    vTaskDelete(NULL);
}

void Every100MsTimerCallback(TimerHandle_t xTimer)
{
    manager.Every100Ms();
}

// Runs inside the allocator: esp_rom_printf doesn't allocate, unlike ESP_LOGx
void OnAllocationFailed(size_t size, uint32_t caps, const char* functionName)
{
    esp_rom_printf("Allocation of %u bytes failed in %s (caps 0x%x, free %u, largest block %u)\n",
        (unsigned)size, functionName ? functionName : "?", (unsigned)caps,
        (unsigned)heap_caps_get_free_size(caps), (unsigned)heap_caps_get_largest_free_block(caps));
}

extern "C" void app_main()
{
    heap_caps_register_failed_alloc_callback(OnAllocationFailed);

ESP_ERROR_CHECK(nvs_flash_init());  // Required for Wi-Fi
    wifi.Init();

    Secrets secrets = {};
    if (!KeyVault::LoadSecrets(secrets) || !wifi.SwitchToStationMode(secrets.WifiSsid, secrets.WifiPass, pdMS_TO_TICKS(10000)))
    {
        ScanLed led;
        ESP_LOGW("MAIN", "STA failed, starting AP config mode");
        wifi.SwitchToAccessPointMode("DOMOTECH_CTRL", "domotech");

        SetupWebServer::Start();

        while (true)
        {
            led.Toggle();
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }

    ESP_LOGI("MAIN", "Started!");

    systemClock.Init();
    homeAssistantBridge.Init(secrets.HaMqttUri, secrets.HaMqttUser, secrets.HaMqttPass);
    manager.Start();

    xTaskCreate(
        ProcessTask,    // Task function
        "PROCESS",      // Name (for debugging)
        4096,           // Stack size in bytes
        NULL,           // Task parameter
        5,              // Task priority (higher = more important)
        NULL            // Optional handle
    );

    TimerHandle_t timerHandle = xTimerCreate(
        "EVERY100MS",            // Name (for debugging)
        pdMS_TO_TICKS(100),      // Period in ticks (100ms)
        pdTRUE,                  // Auto-reload (repeat)
        NULL,                    // Timer ID (not used)
        Every100MsTimerCallback  // Callback function
    );

    if (timerHandle)
        xTimerStart(timerHandle, 0);

    WebServer::Start(
        VERSION,
        storage,
        manager,
        systemClock,
        wifi);

    while (true)
    {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
