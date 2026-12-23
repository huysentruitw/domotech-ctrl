#include <ApiPassword.h>
#include <HomeAssistantBridge.h>
#include <LittleFsStorage.h>
#include <Manager.h>
#include <Wifi.h>

#include "FirmwareRollback.h"
#include "KeyVault.h"
#include "KeyVaultPasswordHashStore.h"
#include "SetupWebServer.h"
#include "Sha256PasswordHasher.h"
#include "SystemClock.h"
#include "WebServer.h"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "nvs_flash.h"

#define POSIX_TIMEZONE "CET-1CEST,M3.5.0/2,M10.5.0/3" // Belgium
#define NEW_FIRMWARE_DEADLINE_SECONDS 60

LittleFsStorage storage;
Wifi wifi;
HomeAssistantBridge homeAssistantBridge;
Manager manager(storage, homeAssistantBridge);
SystemClock systemClock(POSIX_TIMEZONE);
Sha256PasswordHasher passwordHasher;
KeyVaultPasswordHashStore passwordHashStore;
ApiPassword apiPassword(passwordHasher, passwordHashStore);

void ProcessTask(void *arg)
{
    const TickType_t tickPeriod = pdMS_TO_TICKS(100);
    TickType_t lastTick = xTaskGetTickCount();

    while (true)
    {
        manager.ProcessNext();

        while (xTaskGetTickCount() - lastTick >= tickPeriod)
        {
            lastTick += tickPeriod;
            manager.Every100Ms();
        }

        vTaskDelay(1);
    }
}

void OnAllocationFailed(size_t size, uint32_t caps, const char* functionName)
{
    esp_rom_printf("Allocation of %u bytes failed in %s (caps 0x%x, free %u, largest block %u)\n",
        (unsigned)size, functionName ? functionName : "?", (unsigned)caps,
        (unsigned)heap_caps_get_free_size(caps), (unsigned)heap_caps_get_largest_free_block(caps));
}

extern "C" void app_main()
{
    heap_caps_register_failed_alloc_callback(OnAllocationFailed);
    FirmwareRollback::RollBackUnlessMarkedValidWithin(NEW_FIRMWARE_DEADLINE_SECONDS);

    ESP_ERROR_CHECK(nvs_flash_init());  // Required for Wi-Fi
    wifi.Init();

    Secrets secrets = {};
    if (!KeyVault::LoadSecrets(secrets) || !wifi.SwitchToStationMode(secrets.WifiSsid, secrets.WifiPass, pdMS_TO_TICKS(10000)))
    {
        ScanLed led;
        ESP_LOGW("MAIN", "STA failed, starting AP config mode");
        wifi.SwitchToAccessPointMode("DOMOTECH_CTRL", "domotech");

        SetupWebServer::Start(wifi);

        while (true)
        {
            led.Toggle();
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }

    ESP_LOGI("MAIN", "Started!");

    systemClock.Init();
    homeAssistantBridge.Init(secrets.HaMqttUri, secrets.HaMqttUser, secrets.HaMqttPass, manager);
    manager.Start();

    xTaskCreate(
        ProcessTask,    // Task function
        "PROCESS",      // Name (for debugging)
        6144,           // Stack size in bytes
        NULL,           // Task parameter
        5,              // Task priority (higher = more important)
        NULL            // Optional handle
    );

    const bool webServerStarted = WebServer::Start(
        FIRMWARE_VERSION,
        storage,
        manager,
        systemClock,
        wifi,
        homeAssistantBridge,
        apiPassword);

    if (webServerStarted)
        FirmwareRollback::MarkValid();

    // This task ends here, so GET /diagnostics cannot show its stack
    ESP_LOGI("MAIN", "Startup done, minimum free stack: %u bytes", (unsigned)uxTaskGetStackHighWaterMark(NULL));
}
