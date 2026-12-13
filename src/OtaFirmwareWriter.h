#pragma once

#include <IFirmwareWriter.h>

#include "esp_log.h"
#include "esp_ota_ops.h"

class OtaFirmwareWriter final : public IFirmwareWriter
{
public:
    size_t GetCapacity() const noexcept override
    {
        return m_partition ? m_partition->size : 0;
    }

    bool Begin() noexcept override
    {
        return Succeeded(esp_ota_begin(m_partition, OTA_WITH_SEQUENTIAL_WRITES, &m_handle), "begin");
    }

    bool Write(std::span<const uint8_t> data) noexcept override
    {
        return Succeeded(esp_ota_write(m_handle, data.data(), data.size()), "write");
    }

    bool FinishAndValidate() noexcept override
    {
        return Succeeded(esp_ota_end(m_handle), "validate");
    }

    bool Activate() noexcept override
    {
        return Succeeded(esp_ota_set_boot_partition(m_partition), "activate");
    }

    void Abort() noexcept override
    {
        esp_ota_abort(m_handle);
    }

private:
    const esp_partition_t* m_partition = esp_ota_get_next_update_partition(nullptr);
    esp_ota_handle_t m_handle = 0;

    static bool Succeeded(esp_err_t result, const char* step) noexcept
    {
        if (result != ESP_OK)
            ESP_LOGE("FIRMWARE", "Failed to %s the update: %s", step, esp_err_to_name(result));

        return result == ESP_OK;
    }
};
