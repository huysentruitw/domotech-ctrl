#pragma once

#include <ILocalClock.h>

#include <cstddef>
#include <ctime>
#include <optional>

class SystemClock final : public ILocalClock
{
public:
    SystemClock(const char* posixTimeZone) noexcept;

    // The time can be known without a network: it keeps running while the controller restarts. So set the time zone
    // before anything uses the time, and do not wait for Wi-Fi.
    void SetTimeZone() const noexcept;
    void StartSynchronization() const noexcept;

    std::optional<time_t> TryGetTime() const noexcept;
    std::optional<uint16_t> TryGetMinuteOfWeek() const noexcept override;
    struct tm GetCurrentTime() const noexcept;
    size_t WriteCurrentTime(char* buffer, size_t bufferSize) const noexcept;

private:
    const char* m_posixTimeZone;
};
