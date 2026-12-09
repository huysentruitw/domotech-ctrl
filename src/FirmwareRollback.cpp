#include "FirmwareRollback.h"

#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_timer.h"

namespace
{
    esp_timer_handle_t deadline = nullptr;

    bool IsPendingVerify() noexcept
    {
        esp_ota_img_states_t state;
        return esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK
            && state == ESP_OTA_IMG_PENDING_VERIFY;
    }

    void RollBack(void*) noexcept
    {
        ESP_LOGE("FIRMWARE", "The new firmware was not marked valid in time, rolling back");
        esp_ota_mark_app_invalid_rollback_and_reboot();
    }
}

void FirmwareRollback::RollBackUnlessMarkedValidWithin(uint32_t seconds) noexcept
{
    if (!IsPendingVerify())
        return;

    const esp_timer_create_args_t args =
    {
        .callback = RollBack,
        .arg = nullptr,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "rollback",
        .skip_unhandled_events = false,
    };

    if (esp_timer_create(&args, &deadline) == ESP_OK)
        esp_timer_start_once(deadline, (uint64_t)seconds * 1000000);
}

void FirmwareRollback::MarkValid() noexcept
{
    if (deadline)
    {
        esp_timer_stop(deadline);
        esp_timer_delete(deadline);
        deadline = nullptr;
    }

    esp_ota_mark_app_valid_cancel_rollback();
}
