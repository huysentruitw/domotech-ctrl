#include "Filter.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

Filter::Filter(const FilterType type, std::string_view id) noexcept
    : m_type(type)
{
    SetId(id);
}

FilterType Filter::GetType() const noexcept
{
    return m_type;
}

void Filter::WriteDescriptor(IniWriter& iniWriter) const noexcept
{
    iniWriter.WriteSection("Filter");
    iniWriter.WriteKeyValue("Type", GetFilterTypeName(GetType()));

    char key[16];
    char value[64];

    for (std::size_t i = 0; i < m_inputPins.size(); ++i)
    {
        if (const auto& sharedPin = m_inputPins[i])
        {
            const auto keyLen = snprintf(key, sizeof(key), "Input.%zu", i);
            const auto pinName = sharedPin->GetName();
            const auto valueLen = snprintf(value, sizeof(value), "%.*s,%s", (int)pinName.length(), pinName.data(), PinStateTypes[sharedPin->GetState().index()]);
            iniWriter.WriteKeyValue(std::string_view(key, keyLen), std::string_view(value, valueLen));
        }
    }

    for (std::size_t i = 0; i < m_outputPins.size(); ++i)
    {
        if (const auto& sharedPin = m_outputPins[i])
        {
            const auto keyLen = snprintf(key, sizeof(key), "Output.%zu", i);
            const auto pinName = sharedPin->GetName();
            const auto valueLen = snprintf(value, sizeof(value), "%.*s,%s", (int)pinName.length(), pinName.data(), PinStateTypes[sharedPin->GetState().index()]);
            iniWriter.WriteKeyValue(std::string_view(key, keyLen), std::string_view(value, valueLen));
        }
    }

    for (const auto& setting : m_settingDescriptors)
    {
        const auto unit = GetSettingUnitName(setting.Unit);
        const auto valueLen = snprintf(value, sizeof(value), "%.*s,%g,%g,%g,%g",
            (int)unit.length(), unit.data(), setting.Default, setting.Min, setting.Max, setting.Step);
        iniWriter.WriteKeyValue(std::string("Setting.").append(setting.Name), std::string_view(value, valueLen));
    }

    if (!m_memberTypes.empty())
    {
        std::string memberTypes;
        for (const auto type : m_memberTypes)
            memberTypes.append(memberTypes.empty() ? "" : ",").append(GetFilterTypeName(type));

        iniWriter.WriteKeyValue("Members", memberTypes);
    }
}

std::span<const SettingDescriptor> Filter::GetSettingDescriptors() const noexcept
{
    return m_settingDescriptors;
}

void Filter::DefineSettings(std::span<const SettingDescriptor> descriptors) noexcept
{
    m_settingDescriptors = descriptors;
    m_settingValues.clear();
    for (const auto& descriptor : descriptors)
        m_settingValues.push_back(descriptor.Default);
}

float Filter::GetSetting(size_t index) const noexcept
{
    return index < m_settingValues.size() ? m_settingValues[index] : 0.0f;
}

static std::string_view Trim(std::string_view text) noexcept
{
    while (!text.empty() && text.front() == ' ')
        text.remove_prefix(1);
    while (!text.empty() && text.back() == ' ')
        text.remove_suffix(1);
    return text;
}

static bool TryParseFloat(std::string_view text, float& value) noexcept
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

bool Filter::TryApplySettings(std::string_view settings) noexcept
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
    return true;
}

std::string Filter::FormatSettings() const noexcept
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

std::span<const FilterType> Filter::GetMemberTypes() const noexcept
{
    return m_memberTypes;
}

void Filter::DefineMemberTypes(std::span<const FilterType> types) noexcept
{
    m_memberTypes = types;
}

bool Filter::TrySetMembers(std::string_view members) noexcept
{
    std::vector<std::string> ids;

    while (!members.empty())
    {
        const size_t comma = members.find(',');
        const std::string_view id = Trim(members.substr(0, comma));
        members = comma == std::string_view::npos ? std::string_view() : members.substr(comma + 1);

        if (!id.empty() && std::find(ids.begin(), ids.end(), id) == ids.end())
            ids.emplace_back(id);
    }

    if (!ids.empty() && m_memberTypes.empty())
        return false;

    m_members = std::move(ids);
    return true;
}

bool Filter::RemoveMember(std::string_view id) noexcept
{
    return std::erase(m_members, id) > 0;
}

std::string Filter::FormatMembers() const noexcept
{
    std::string members;
    for (const auto& id : m_members)
        members.append(members.empty() ? "" : ",").append(id);

    return members;
}

void Filter::WriteConfig(IniWriter& iniWriter) const noexcept
{
    iniWriter.WriteSection("Filter");
    iniWriter.WriteKeyValue("Id", GetId());
    iniWriter.WriteKeyValue("Type", GetFilterTypeName(GetType()));
}
