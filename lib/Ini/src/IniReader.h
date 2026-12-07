#pragma once

#include <functional>
#include <string>
#include <utility>

class IniReader final
{
public:
    IniReader() noexcept = default;

    void Feed(const char* data, size_t len) noexcept;

    void Finalize() noexcept;

    // Handlers are taken by value and moved in: one std::function construction instead of two
    void OnSection(std::function<void(std::string_view /*section*/)> handler) noexcept
    {
        m_sectionHandler = std::move(handler);
    }

    void OnKeyValue(std::function<void(std::string_view /*section*/, std::string_view /*key*/, std::string_view /*value*/)> handler) noexcept
    {
        m_keyValueHandler = std::move(handler);
    }

private:
    void ProcessLine(std::string_view line) noexcept;
    static std::string_view Trim(std::string_view s) noexcept;

    std::string m_buffer;
    std::string m_currentSection;

    std::function<void(std::string_view)> m_sectionHandler;
    std::function<void(std::string_view, std::string_view, std::string_view)> m_keyValueHandler;
};
