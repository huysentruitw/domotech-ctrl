#include "RestartReason.h"

#include "esp_system.h"

const char* DescribeLastRestart() noexcept
{
    switch (esp_reset_reason())
    {
        case ESP_RST_POWERON: return "power on";
        case ESP_RST_SW: return "requested (restart or firmware update)";
        case ESP_RST_PANIC: return "crash";
        case ESP_RST_TASK_WDT: return "watchdog, the control loop or another task hung";
        case ESP_RST_INT_WDT:
        case ESP_RST_WDT: return "watchdog, the processor hung";
        case ESP_RST_BROWNOUT: return "supply voltage too low";
        case ESP_RST_USB:
        case ESP_RST_JTAG: return "USB or debugger";
        default: return "unknown";
    }
}
