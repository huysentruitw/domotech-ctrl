#include <ApiPassword.h>
#include <Bus.h>
#include <HomeAssistantBridge.h>
#include <LittleFsStorage.h>
#include <Manager.h>
#include <ScanHistory.h>
#include <Wifi.h>

#include "FirmwareRollback.h"
#include "HealthTask.h"
#include "KeyVault.h"
#include "KeyVaultPasswordHashStore.h"
#include "SetupWebServer.h"
#include "Sha256PasswordHasher.h"
#include "SystemClock.h"
#include "WebServer.h"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_task_wdt.h"
#include "nvs_flash.h"

#define POSIX_TIMEZONE "CET-1CEST,M3.5.0/2,M10.5.0/3" // Belgium
#define NEW_FIRMWARE_DEADLINE_SECONDS 60

#define SETUP_SSID "DOMOTECH_CTRL"
#define SETUP_PASSWORD "domotech"
#define SETUP_AFTER_SECONDS (5 * 60) // Longer than a router needs to start after a power cut
#define SETUP_RECONNECT_SECONDS 30
#define SETUP_RECONNECT_SECONDS_IN_USE (5 * 60) // While someone joined the access point, which reconnecting disturbs

LittleFsStorage storage;
Wifi wifi;
HomeAssistantBridge homeAssistantBridge;
SystemClock systemClock(POSIX_TIMEZONE);
BusDriver busDriver;
ScanHistory scanHistory(systemClock);
Bus bus(busDriver, scanHistory);
Manager manager(bus, storage, homeAssistantBridge, systemClock);
Sha256PasswordHasher passwordHasher;
KeyVaultPasswordHashStore passwordHashStore;
ApiPassword apiPassword(passwordHasher, passwordHashStore);

void ProcessTask(void *arg)
{
    const TickType_t tickPeriod = pdMS_TO_TICKS(100);
    TickType_t lastTick = xTaskGetTickCount();

    // Restarts the controller when this loop hangs (see sdkconfig.defaults)
    ESP_ERROR_CHECK(esp_task_wdt_add(NULL));

    while (true)
    {
        esp_task_wdt_reset();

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

void RunSetupMode()
{
    ScanLed led;
    ESP_LOGW("MAIN", "Not configured, starting AP config mode");
    wifi.StartAccessPoint(SETUP_SSID, SETUP_PASSWORD);

    SetupWebServer::Start(wifi);

    while (true)
    {
        led.Toggle();
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void RunSetupModeUntilConnected()
{
    ESP_LOGW("MAIN", "Still no Wi-Fi, opening the setup AP next to it");
    if (wifi.OpenAccessPoint(SETUP_SSID, SETUP_PASSWORD))
        SetupWebServer::Start(wifi);

    uint32_t secondsSinceReconnect = 0;
    while (!wifi.WaitUntilConnected(pdMS_TO_TICKS(SETUP_RECONNECT_SECONDS * 1000)))
    {
        secondsSinceReconnect += SETUP_RECONNECT_SECONDS;
        if (wifi.HasAccessPointClients() && secondsSinceReconnect < SETUP_RECONNECT_SECONDS_IN_USE)
            continue;

        wifi.Reconnect();
        secondsSinceReconnect = 0;
    }

    SetupWebServer::Stop();
    wifi.CloseAccessPoint();
}

extern "C" void app_main()
{
    heap_caps_register_failed_alloc_callback(OnAllocationFailed);
    FirmwareRollback::RollBackUnlessMarkedValidWithin(NEW_FIRMWARE_DEADLINE_SECONDS);

    ESP_ERROR_CHECK(nvs_flash_init());  // Required for Wi-Fi
    wifi.Init();

    Secrets secrets = {};
    if (!KeyVault::LoadSecrets(secrets))
        RunSetupMode();

    wifi.StartStation(secrets.WifiSsid, secrets.WifiPass);

    // The modules and filters must not wait for Wi-Fi: after a power cut the router may take minutes, or stay away
    homeAssistantBridge.Init(secrets.HaMqttUri, secrets.HaMqttUser, secrets.HaMqttPass, FIRMWARE_VERSION, manager);
    systemClock.Init();
    busDriver.Init();
    manager.Start();

    xTaskCreate(
        ProcessTask,    // Task function
        "PROCESS",      // Name (for debugging)
        6144,           // Stack size in bytes
        NULL,           // Task parameter
        5,              // Task priority (higher = more important)
        NULL            // Optional handle
    );

    ESP_LOGI("MAIN", "Started, waiting for Wi-Fi");

    if (!wifi.WaitUntilConnected(pdMS_TO_TICKS(SETUP_AFTER_SECONDS * 1000)))
        RunSetupModeUntilConnected();

    ESP_LOGI("MAIN", "Wi-Fi connected");

    homeAssistantBridge.Connect();
    HealthTask::Start(manager, systemClock, wifi, homeAssistantBridge);

    const bool webServerStarted = WebServer::Start(
        FIRMWARE_VERSION,
        storage,
        manager,
        systemClock,
        wifi,
        homeAssistantBridge,
        apiPassword,
        scanHistory);

    if (webServerStarted)
        FirmwareRollback::MarkValid();

    // This task ends here, so GET /diagnostics cannot show its stack
    ESP_LOGI("MAIN", "Startup done, minimum free stack: %u bytes", (unsigned)uxTaskGetStackHighWaterMark(NULL));
}
