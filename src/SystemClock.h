#pragma once

#include <cstddef>
#include <ctime>

class SystemClock final
{
public:
    SystemClock(const char* posixTimeZone) noexcept;

    void Init() const noexcept;

    struct tm GetCurrentTime() const noexcept;
    size_t WriteCurrentTime(char* buffer, size_t bufferSize) const noexcept;

private:
    const char* m_posixTimeZone;
};
