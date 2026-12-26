#pragma once

#include <cstddef>
#include <ctime>
#include <optional>

class SystemClock final
{
public:
    SystemClock(const char* posixTimeZone) noexcept;

    void Init() const noexcept;

    std::optional<time_t> TryGetTime() const noexcept;
    struct tm GetCurrentTime() const noexcept;
    size_t WriteCurrentTime(char* buffer, size_t bufferSize) const noexcept;

private:
    const char* m_posixTimeZone;
};
