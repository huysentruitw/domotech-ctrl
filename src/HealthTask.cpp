#include "HealthTask.h"

#include "LastRestart.h"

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
        Manager& manager;
        const SystemClock& systemClock;
        const Wifi& wifi;
        HomeAssistantBridge& homeAssistantBridge;
    };

    std::optional<time_t> TryGetStartTime(const SystemClock& systemClock) noexcept
    {
        const auto now = systemClock.TryGetTime();
        if (!now)
            return std::nullopt;

        const time_t secondsSinceStart = esp_timer_get_time() / 1000000;
        return *now - secondsSinceStart;
    }

    void Run(void* arg) noexcept
    {
        const std::unique_ptr<Context> context(static_cast<Context*>(arg));

        ControllerHealth health = {};
        health.LastRestart = DescribeLastRestart();

        for (uint32_t reportCount = 0;; reportCount++)
        {
            // The signal always varies a little, so reading it for every report would publish every report
            const bool isWifiSignalDue = reportCount % ReportsPerMinute == 0;
            if (isWifiSignalDue)
                health.WifiRssi = context->wifi.TryGetRssi();

            if (!health.StartedAt)
                health.StartedAt = TryGetStartTime(context->systemClock);

            health.ModulesNotAnswering = context->manager.DescribeModulesNotAnswering();
            context->homeAssistantBridge.ReportHealth(health);
            context->homeAssistantBridge.ReportFilterAvailability(context->manager.GetFilterAvailability());

            vTaskDelay(pdMS_TO_TICKS(SecondsBetweenReports * 1000));
        }
    }
}

void HealthTask::Start(Manager& manager, const SystemClock& systemClock, const Wifi& wifi, HomeAssistantBridge& homeAssistantBridge) noexcept
{
    auto context = std::unique_ptr<Context>(new Context { manager, systemClock, wifi, homeAssistantBridge });
    if (xTaskCreate(Run, TAG, 6144, context.get(), 1, nullptr) == pdPASS)
        context.release();
    else
        ESP_LOGE(TAG, "Failed to start");
}
