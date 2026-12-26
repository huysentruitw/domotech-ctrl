#include "SystemClock.h"

#include "esp_sntp.h"

namespace
{
    // The clock starts in 1970, so an earlier time than this means that it is not set
    constexpr time_t StartOf2025 = 1735689600;
}

SystemClock::SystemClock(const char* posixTimeZone) noexcept
    : m_posixTimeZone(posixTimeZone)
{
}

void SystemClock::Init() const noexcept
{
    setenv("TZ", m_posixTimeZone, 1);
    tzset();
    
    esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "pool.ntp.org");
    esp_sntp_init();
}

std::optional<time_t> SystemClock::TryGetTime() const noexcept
{
    const time_t now = time(nullptr);
    return now >= StartOf2025 ? std::optional<time_t>(now) : std::nullopt;
}

struct tm SystemClock::GetCurrentTime() const noexcept
{
    time_t now;
    time(&now);

    struct tm timeInfo;
    localtime_r(&now, &timeInfo);

    return timeInfo;
}

size_t SystemClock::WriteCurrentTime(char* buffer, size_t bufferSize) const noexcept
{
    struct tm currentTime = GetCurrentTime();
    return strftime(buffer, bufferSize, "%Y-%m-%d %H:%M:%S", &currentTime);
}
