#pragma once

#include <cstdint>

struct ScanCounters
{
    uint32_t Scans = 0;    // Polls and commands, answered or not
    uint32_t Retries = 0;  // Extra attempts before an answer
    uint32_t Failures = 0; // Without an answer, not even after the retries
};
