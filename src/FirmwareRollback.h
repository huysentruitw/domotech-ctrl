#pragma once

#include <cstdint>

class FirmwareRollback final
{
public:
    FirmwareRollback() = delete;

    static void RollBackUnlessMarkedValidWithin(uint32_t seconds) noexcept;
    static void MarkValid() noexcept;
};
