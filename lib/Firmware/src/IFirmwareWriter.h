#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

class IFirmwareWriter
{
public:
    virtual ~IFirmwareWriter() = default;

    virtual size_t GetCapacity() const noexcept = 0;
    virtual bool Begin() noexcept = 0;
    virtual bool Write(std::span<const uint8_t> data) noexcept = 0;
    virtual bool FinishAndValidate() noexcept = 0;
    virtual bool Activate() noexcept = 0;
    virtual void Abort() noexcept = 0;
};
