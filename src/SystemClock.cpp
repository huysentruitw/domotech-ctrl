#include "SystemClock.h"

#include "esp_sntp.h"

namespace
{
    constexpr time_t InvalidTime = 1735689600; // Start of 2025
}

SystemClock::SystemClock(const char* posixTimeZone) noexcept
    : m_posixTimeZone(posixTimeZone)
{
}

void SystemClock::SetTimeZone() const noexcept
{
    setenv("TZ", m_posixTimeZone, 1);
    tzset();
}

void SystemClock::StartSynchronization() const noexcept
{
    esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "pool.ntp.org");
    esp_sntp_init();
}

std::optional<time_t> SystemClock::TryGetTime() const noexcept
{
    const time_t now = time(nullptr);
    return now >= InvalidTime ? std::optional<time_t>(now) : std::nullopt;
}

std::optional<uint16_t> SystemClock::TryGetMinuteOfWeek() const noexcept
{
    const auto now = TryGetTime();
    if (!now)
        return std::nullopt;

    struct tm timeInfo;
    localtime_r(&*now, &timeInfo);

    const int daysSinceMonday = (timeInfo.tm_wday + 6) % 7; // tm_wday counts from Sunday
    return daysSinceMonday * MinutesPerDay + timeInfo.tm_hour * 60 + timeInfo.tm_min;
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
