#pragma once

#include <cstddef>
#include <ctime>

class SystemClock final
{
public:
    SystemClock(const char* posixTimeZone) noexcept;

    void Init() const noexcept;

    struct tm GetCurrentTime() const noexcept;
    // Writes the current local time as "YYYY-MM-DD HH:MM:SS" and returns its length (0 if it doesn't fit)
    size_t WriteCurrentTime(char* buffer, size_t bufferSize) const noexcept;

private:
    const char* m_posixTimeZone;
};
