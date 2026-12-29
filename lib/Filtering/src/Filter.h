#pragma once

#include <IniWriter.h>
#include <Node.h>

#include "FilterType.h"
#include "WeeklySchedule.h"

#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using PinConnections = std::vector<std::pair<std::shared_ptr<Pin>, std::shared_ptr<Pin>>>; // (input, output)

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

    // The types of filters it can have as members; empty when it cannot have any
    std::span<const FilterType> GetMemberTypes() const noexcept;

    const std::vector<std::string>& GetMembers() const noexcept { return m_members; }
    bool TrySetMembers(std::string_view members) noexcept; // Filter ids, separated by commas
    bool RemoveMember(std::string_view id) noexcept;
    std::string FormatMembers() const noexcept;

    // Has no values when this type of filter cannot follow a schedule
    const WeeklySchedule& GetSchedule() const noexcept { return m_schedule; }
    bool TrySetSchedule(std::string_view schedule) noexcept { return m_schedule.TrySet(schedule); }

    // The name, settings, members and schedule of a filter of the same type
    void CopyConfiguration(const Filter& other) noexcept;

    // Connects it to modules. A connection that stays is not made again: that could switch a relay
    void SetConnections(const PinConnections& connections) noexcept;

protected:
    void DefineMemberTypes(std::span<const FilterType> types) noexcept;
    void DefineScheduleValues(std::span<const std::string_view> values) noexcept;

private:
    const FilterType m_type;
    std::string m_name;
    std::span<const FilterType> m_memberTypes;
    std::vector<std::string> m_members;
    WeeklySchedule m_schedule;
    std::vector<std::pair<std::weak_ptr<Pin>, std::weak_ptr<Pin>>> m_connections; // Weak, as modules own their pins
};
