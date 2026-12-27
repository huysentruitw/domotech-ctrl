#pragma once

#include "IrCode.h"

#include <cstdint>
#include <optional>

// Tells a module with an IR receiver which of the learned codes it received. Codes are numbered from 1 to MaxCodes.
class IIrCodeMatcher
{
public:
    // Every module with an IR receiver has an output for each of them, so do not lower it
    static constexpr uint8_t MaxCodes = 20;

    virtual ~IIrCodeMatcher() = default;

    virtual std::optional<uint8_t> FindMatch(const IrCode& received) const noexcept = 0;

    // False when no learned code starts like this
    virtual bool CanMatch(const IrCode& start) const noexcept = 0;
};
