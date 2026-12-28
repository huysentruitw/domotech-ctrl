#include "SystemClock.h"

#include "esp_sntp.h"
#include "esp_timer.h"

namespace
{
    constexpr time_t InvalidTime = 1735689600; // Start of 2025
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
    return now >= InvalidTime ? std::optional<time_t>(now) : std::nullopt;
}

std::optional<struct tm> SystemClock::TryGetLocalTime() const noexcept
{
    const auto now = TryGetTime();
    if (!now)
        return std::nullopt;

    struct tm timeInfo;
    localtime_r(&*now, &timeInfo);
    return timeInfo;
}

uint32_t SystemClock::GetSecondsSinceStart() const noexcept
{
    return static_cast<uint32_t>(esp_timer_get_time() / 1000000);
}

size_t SystemClock::WriteCurrentTime(char* buffer, size_t bufferSize) const noexcept
{
    const auto localTime = TryGetLocalTime();
    const struct tm timeInfo = localTime.value_or(tm {});
    return strftime(buffer, bufferSize, localTime ? "%Y-%m-%d %H:%M:%S" : "unknown", &timeInfo);
}
