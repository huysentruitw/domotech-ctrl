#pragma once

#include <ILocalClock.h>
#include <IUptimeClock.h>

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <optional>

class SystemClock final : public ILocalClock, public IUptimeClock
{
public:
    SystemClock(const char* posixTimeZone) noexcept;

    // Does not need Wi-Fi yet: the synchronization retries until it works. Without Wi-Fi, the time can still be known,
    // as it keeps running while the controller restarts.
    void Init() const noexcept;

    std::optional<time_t> TryGetTime() const noexcept;
    std::optional<struct tm> TryGetLocalTime() const noexcept override;
    uint32_t GetSecondsSinceStart() const noexcept override;
    size_t WriteCurrentTime(char* buffer, size_t bufferSize) const noexcept;

private:
    const char* m_posixTimeZone;
};
