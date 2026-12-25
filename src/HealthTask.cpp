#include "HealthTask.h"

#include "WebServer.h"

#include <HealthReporter.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <cstdint>
#include <ctime>
#include <memory>
#include <optional>

#define TAG "HEALTH"

namespace
{
    constexpr uint32_t SecondsBetweenReports = 5;
    constexpr uint32_t ReportsPerMinute = 60 / SecondsBetweenReports;

    struct Context
    {
        std::string_view firmwareVersion;
        Manager& manager;
        const Wifi& wifi;
        const HomeAssistantBridge& homeAssistantBridge;
    };

    std::optional<int8_t> TryGetRssi(const Wifi& wifi) noexcept
    {
        const int8_t rssi = wifi.GetRssi();
        return rssi > INT8_MIN ? std::optional<int8_t>(rssi) : std::nullopt;
    }

    std::optional<time_t> TryGetStartTime() noexcept
    {
        constexpr time_t Year2025 = 1735689600;
        const time_t now = time(nullptr);
        const bool isClockSet = now >= Year2025;
        return isClockSet ? std::optional<time_t>(now - esp_timer_get_time() / 1000000) : std::nullopt;
    }

    void Run(void* arg)
    {
        const std::unique_ptr<Context> context(static_cast<Context*>(arg));
        HealthReporter reporter(context->homeAssistantBridge.GetMqttClient());

        ControllerHealth health = {};
        health.FirmwareVersion = context->firmwareVersion;
        health.LastRestart = DescribeLastRestart();

        for (uint32_t i = 0;; i++)
        {
            if (i % ReportsPerMinute == 0)
                health.WifiRssi = TryGetRssi(context->wifi);

            if (!health.StartedAt)
                health.StartedAt = TryGetStartTime();

            health.SilentModules = context->manager.DescribeModulesNotAnswering();

            if (context->homeAssistantBridge.GetMqttStatus().GetState() == MqttState::Connected)
                reporter.PublishChanges(health, context->manager.GetFilterAvailability());
            else
                reporter.PublishEverythingNextTime();

            vTaskDelay(pdMS_TO_TICKS(SecondsBetweenReports * 1000));
        }
    }
}

void HealthTask::Start(std::string_view firmwareVersion, Manager& manager, const Wifi& wifi, const HomeAssistantBridge& homeAssistantBridge) noexcept
{
    auto context = std::unique_ptr<Context>(new Context { firmwareVersion, manager, wifi, homeAssistantBridge });
    if (xTaskCreate(Run, TAG, 6144, context.get(), 1, nullptr) == pdPASS)
        context.release();
    else
        ESP_LOGE(TAG, "Failed to start");
}
