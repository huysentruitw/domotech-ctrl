#pragma once

#include <IFirmwareWriter.h>

#include <vector>

class MockFirmwareWriter final : public IFirmwareWriter
{
public:
    size_t Capacity = 0x180000;
    bool FailBegin = false;
    bool FailWrites = false;
    bool FailValidation = false;
    bool FailActivation = false;

    bool Begun = false;
    bool Finished = false;
    bool Activated = false;
    int AbortCount = 0;
    std::vector<uint8_t> Written;

    size_t GetCapacity() const noexcept override
    {
        return Capacity;
    }

    bool Begin() noexcept override
    {
        Begun = !FailBegin;
        return Begun;
    }

    bool Write(std::span<const uint8_t> data) noexcept override
    {
        if (FailWrites)
            return false;

        Written.insert(Written.end(), data.begin(), data.end());
        return true;
    }

    bool FinishAndValidate() noexcept override
    {
        Finished = true;
        return !FailValidation;
    }

    bool Activate() noexcept override
    {
        Activated = !FailActivation;
        return Activated;
    }

    void Abort() noexcept override
    {
        AbortCount++;
    }
};
