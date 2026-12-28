#include "Filter.h"

#include <algorithm>
#include <cstdio>

static std::string_view Trim(std::string_view text) noexcept
{
    while (!text.empty() && text.front() == ' ')
        text.remove_prefix(1);
    while (!text.empty() && text.back() == ' ')
        text.remove_suffix(1);
    return text;
}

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

    for (const auto& setting : GetSettingDescriptors())
        iniWriter.WriteKeyValue(std::string("Setting.").append(setting.Name), setting.Describe());

    if (!m_memberTypes.empty())
    {
        std::string memberTypes;
        for (const auto type : m_memberTypes)
            memberTypes.append(memberTypes.empty() ? "" : ",").append(GetFilterTypeName(type));

        iniWriter.WriteKeyValue("Members", memberTypes);
    }

    if (!m_schedule.GetValues().empty())
    {
        std::string values;
        for (const auto value : m_schedule.GetValues())
            values.append(values.empty() ? "" : ",").append(value);

        iniWriter.WriteKeyValue("Schedule", values);
    }
}

std::span<const FilterType> Filter::GetMemberTypes() const noexcept
{
    return m_memberTypes;
}

void Filter::DefineMemberTypes(std::span<const FilterType> types) noexcept
{
    m_memberTypes = types;
}

void Filter::DefineScheduleValues(std::span<const std::string_view> values) noexcept
{
    m_schedule = WeeklySchedule(values);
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

void Filter::CopyConfiguration(const Filter& other) noexcept
{
    m_name = other.m_name;
    m_members = other.m_members;
    m_schedule = other.m_schedule;
    TryApplySettings(other.FormatSettings());
}

void Filter::SetConnections(const PinConnections& connections) noexcept
{
    // The old ones first, or a moving shutter could switch on both of its relays when its outputs are swapped
    for (const auto& [inputPin, outputPin] : m_connections)
    {
        if (std::find(connections.begin(), connections.end(), std::pair(inputPin.lock(), outputPin.lock())) == connections.end())
            Pin::Disconnect(inputPin, outputPin);
    }

    for (const auto& [inputPin, outputPin] : connections)
        Pin::Connect(inputPin, outputPin); // Does nothing when they are connected already

    m_connections.assign(connections.begin(), connections.end());
}

void Filter::WriteConfig(IniWriter& iniWriter) const noexcept
{
    iniWriter.WriteSection("Filter");
    iniWriter.WriteKeyValue("Id", GetId());
    iniWriter.WriteKeyValue("Type", GetFilterTypeName(GetType()));
}
