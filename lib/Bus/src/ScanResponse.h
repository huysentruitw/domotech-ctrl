#pragma once

#include <cstdint>

struct ScanResponse
{
    bool Success;
    bool RespondedWithTypeAndData = false;
    uint8_t ModuleType = 0; // Only valid if RespondedWithTypeAndData is true
    uint16_t Data = 0; // Only valid if RespondedWithTypeAndData is true
    uint8_t Retries = 0; // Extra attempts it took; only valid if Success is true
};
