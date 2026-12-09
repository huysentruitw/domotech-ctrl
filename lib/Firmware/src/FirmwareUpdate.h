#pragma once

#include "FirmwareUpdateStatus.h"
#include "IFirmwareWriter.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

class FirmwareUpdate final
{
public:
    static constexpr uint8_t ImageMagic = 0xE9;
    static constexpr size_t AppDescriptionOffset = 32;
    static constexpr uint32_t AppDescriptionMagic = 0xABCD5432;
    static constexpr size_t HeaderSize = AppDescriptionOffset + sizeof(AppDescriptionMagic);

    explicit FirmwareUpdate(IFirmwareWriter& writer) noexcept;
    ~FirmwareUpdate() noexcept;

    FirmwareUpdate(const FirmwareUpdate&) = delete;
    FirmwareUpdate& operator=(const FirmwareUpdate&) = delete;

    FirmwareUpdateStatus Begin(size_t imageSize) noexcept;
    FirmwareUpdateStatus Write(std::span<const uint8_t> chunk) noexcept;
    FirmwareUpdateStatus Finish() noexcept;

private:
    enum class State
    {
        Idle,
        Writing,
        Done,
    };

    IFirmwareWriter& m_writer;
    State m_state = State::Idle;
    FirmwareUpdateStatus m_status = FirmwareUpdateStatus::NoError;
    size_t m_imageSize = 0;
    size_t m_received = 0;
    std::array<uint8_t, HeaderSize> m_header = {};

    FirmwareUpdateStatus TakeHeader(std::span<const uint8_t>& chunk) noexcept;
    FirmwareUpdateStatus Fail(FirmwareUpdateStatus status) noexcept;
    bool IsAppImageHeader() const noexcept;
};
