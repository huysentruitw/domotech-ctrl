#pragma once

#include <IniWriter.h>
#include <Node.h>

#include "FilterType.h"
#include "SettingDescriptor.h"

#include <span>
#include <string>
#include <vector>

class Filter : public Node
{
public:
    Filter(const FilterType type, std::string_view id) noexcept;
    virtual ~Filter() noexcept = default;

    FilterType GetType() const noexcept;

    const std::string& GetName() const noexcept { return m_name; }
    void SetName(std::string_view name) noexcept { m_name = name; }

    void WriteDescriptor(IniWriter& iniWriter) const noexcept;
    void WriteConfig(IniWriter& iniWriter) const noexcept;

    virtual void Every100Ms() noexcept { }

    std::span<const SettingDescriptor> GetSettingDescriptors() const noexcept;

    bool TryApplySettings(std::string_view settings) noexcept;
    std::string FormatSettings() const noexcept;

    // The types of filters it can have as members; empty when it cannot have any
    std::span<const FilterType> GetMemberTypes() const noexcept;

    const std::vector<std::string>& GetMembers() const noexcept { return m_members; }
    bool TrySetMembers(std::string_view members) noexcept; // Filter ids, separated by commas
    bool RemoveMember(std::string_view id) noexcept;
    std::string FormatMembers() const noexcept;

protected:
    void DefineSettings(std::span<const SettingDescriptor> descriptors) noexcept;
    float GetSetting(size_t index) const noexcept;

    void DefineMemberTypes(std::span<const FilterType> types) noexcept;

private:
    const FilterType m_type;
    std::string m_name;
    std::span<const SettingDescriptor> m_settingDescriptors;
    std::vector<float> m_settingValues;
    std::span<const FilterType> m_memberTypes;
    std::vector<std::string> m_members;
};
