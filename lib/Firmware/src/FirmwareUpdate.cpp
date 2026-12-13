#include "FirmwareUpdate.h"

#include <algorithm>

FirmwareUpdate::FirmwareUpdate(IFirmwareWriter& writer) noexcept
    : m_writer(writer)
{
}

FirmwareUpdate::~FirmwareUpdate() noexcept
{
    if (m_state == State::Writing)
        m_writer.Abort();
}

FirmwareUpdateStatus FirmwareUpdate::Begin(size_t imageSize) noexcept
{
    if (imageSize == 0)
        return Fail(FirmwareUpdateStatus::EmptyImage);

    if (imageSize < HeaderSize)
        return Fail(FirmwareUpdateStatus::NotAnAppImage);

    const size_t capacity = m_writer.GetCapacity();
    if (capacity == 0)
        return Fail(FirmwareUpdateStatus::NoUpdatePartition);

    if (imageSize > capacity)
        return Fail(FirmwareUpdateStatus::ImageTooLarge);

    if (!m_writer.Begin())
        return Fail(FirmwareUpdateStatus::FailedToBegin);

    m_imageSize = imageSize;
    m_state = State::Writing;
    return m_status;
}

FirmwareUpdateStatus FirmwareUpdate::Write(std::span<const uint8_t> chunk) noexcept
{
    if (m_state != State::Writing)
        return m_status;

    if (chunk.size() > m_imageSize - m_received)
        return Fail(FirmwareUpdateStatus::SizeMismatch);

    if (m_received < HeaderSize && TakeHeader(chunk) != FirmwareUpdateStatus::NoError)
        return m_status;

    if (!chunk.empty() && !m_writer.Write(chunk))
        return Fail(FirmwareUpdateStatus::FailedToWrite);

    m_received += chunk.size();
    return m_status;
}

FirmwareUpdateStatus FirmwareUpdate::Finish() noexcept
{
    if (m_state != State::Writing)
        return m_status;

    if (m_received != m_imageSize)
        return Fail(FirmwareUpdateStatus::SizeMismatch);

    m_state = State::Done;

    if (!m_writer.FinishAndValidate())
        return Fail(FirmwareUpdateStatus::InvalidImage);

    if (!m_writer.Activate())
        return Fail(FirmwareUpdateStatus::FailedToActivate);

    return m_status;
}

FirmwareUpdateStatus FirmwareUpdate::TakeHeader(std::span<const uint8_t>& chunk) noexcept
{
    const size_t taken = std::min(chunk.size(), HeaderSize - m_received);
    std::copy_n(chunk.begin(), taken, m_header.begin() + m_received);
    m_received += taken;
    chunk = chunk.subspan(taken);

    if (m_received < HeaderSize)
        return m_status;

    if (!IsAppImageHeader())
        return Fail(FirmwareUpdateStatus::NotAnAppImage);

    if (!m_writer.Write(m_header))
        return Fail(FirmwareUpdateStatus::FailedToWrite);

    return m_status;
}

FirmwareUpdateStatus FirmwareUpdate::Fail(FirmwareUpdateStatus status) noexcept
{
    if (m_state == State::Writing)
        m_writer.Abort();

    m_state = State::Done;
    m_status = status;
    return status;
}

bool FirmwareUpdate::IsAppImageHeader() const noexcept
{
    uint32_t appDescriptionMagic = 0;
    for (size_t i = 0; i < sizeof(AppDescriptionMagic); i++)
        appDescriptionMagic |= static_cast<uint32_t>(m_header[AppDescriptionOffset + i]) << (8 * i);

    return m_header[0] == ImageMagic && appDescriptionMagic == AppDescriptionMagic;
}
