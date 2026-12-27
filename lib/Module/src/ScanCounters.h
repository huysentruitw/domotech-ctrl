#pragma once

#include <cstdint>

struct ScanCounters
{
    uint32_t Scans = 0;    // Polls of modules, answered or not
    uint32_t Retries = 0;  // Extra attempts it took before a module answered
    uint32_t Failures = 0; // Polls and commands that a module did not answer, not even after the retries
};
