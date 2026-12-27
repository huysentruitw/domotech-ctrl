#include "Node.h"

#include <cstdio>
#include <cstdlib>
#include <utility>

namespace
{
    std::string_view Trim(std::string_view text) noexcept
    {
        while (!text.empty() && text.front() == ' ')
            text.remove_prefix(1);
        while (!text.empty() && text.back() == ' ')
            text.remove_suffix(1);
        return text;
    }

    bool TryParseFloat(std::string_view text, float& value) noexcept
    {
        char buffer[24];
        if (text.empty() || text.length() >= sizeof(buffer))
            return false;

        text.copy(buffer, text.length());
        buffer[text.length()] = '\0';

        char* end = nullptr;
        value = strtof(buffer, &end);
        return end == buffer + text.length();
    }
}

std::span<const SettingDescriptor> Node::GetSettingDescriptors() const noexcept
{
    return m_settingDescriptors;
}

void Node::DefineSettings(std::span<const SettingDescriptor> descriptors) noexcept
{
    m_settingDescriptors = descriptors;
    m_settingValues.clear();
    for (const auto& descriptor : descriptors)
        m_settingValues.push_back(descriptor.Default);
}

float Node::GetSetting(size_t index) const noexcept
{
    return index < m_settingValues.size() ? m_settingValues[index] : 0.0f;
}

bool Node::TryApplySettings(std::string_view settings) noexcept
{
    auto values = m_settingValues;

    while (!Trim(settings).empty())
    {
        const size_t comma = settings.find(',');
        const std::string_view entry = settings.substr(0, comma);
        settings = comma == std::string_view::npos ? std::string_view() : settings.substr(comma + 1);

        const size_t colon = entry.find(':');
        if (colon == std::string_view::npos)
            return false;

        const std::string_view name = Trim(entry.substr(0, colon));
        float value;
        if (!TryParseFloat(Trim(entry.substr(colon + 1)), value))
            return false;

        size_t index = 0;
        while (index < m_settingDescriptors.size() && m_settingDescriptors[index].Name != name)
            index++;

        if (index == m_settingDescriptors.size() || !m_settingDescriptors[index].IsValid(value))
            return false;

        values[index] = value;
    }

    m_settingValues = std::move(values);
    OnSettingsChanged();
    return true;
}

std::string Node::FormatSettings() const noexcept
{
    std::string settings;
    char value[24];

    for (size_t i = 0; i < m_settingDescriptors.size(); i++)
    {
        if (!settings.empty())
            settings.push_back(',');

        settings.append(m_settingDescriptors[i].Name).push_back(':');
        settings.append(value, snprintf(value, sizeof(value), "%g", m_settingValues[i]));
    }

    return settings;
}
