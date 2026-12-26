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

    // Called after loading, before the first Every100Ms, when the power was off: what was on must then not come back on
    virtual void OnPowerLost() noexcept { }

    std::span<const SettingDescriptor> GetSettingDescriptors() const noexcept;

    bool TryApplySettings(std::string_view settings) noexcept;
    std::string FormatSettings() const noexcept;

protected:
    void DefineSettings(std::span<const SettingDescriptor> descriptors) noexcept;
    float GetSetting(size_t index) const noexcept;

    // Call from Every100Ms. The modules keep their state while the controller restarts, so tell them once what it is now.
    // This waits until the modules had time to report their inputs: an output that stays on must not go off in between
    void SendOutputsOnceAfterStart() noexcept;

private:
    static constexpr uint8_t SendOutputsAfterIn100Ms = 10;

    const FilterType m_type;
    std::string m_name;
    std::span<const SettingDescriptor> m_settingDescriptors;
    std::vector<float> m_settingValues;
    uint8_t m_sendOutputsIn100Ms = SendOutputsAfterIn100Ms; // 0 when sent
};
