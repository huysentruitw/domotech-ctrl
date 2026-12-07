#pragma once

#include <string>

class IniWriter final
{
public:
    // reserve: expected content size, to avoid reallocations when it is known up front
    explicit IniWriter(size_t reserve = 0) noexcept;

    void WriteSection(std::string_view section) noexcept;
    void WriteKeyValue(std::string_view key, std::string_view value) noexcept;
    void WriteComment(std::string_view comment) noexcept;

    const std::string& GetContent() const noexcept;

    // Moves the content out (no copy); the writer is empty afterwards
    std::string Release() noexcept;

private:
    bool m_isFirstSection = true;
    std::string m_content;
};
