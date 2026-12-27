#pragma once

#include "Pin.h"
#include "SettingDescriptor.h"

#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

class Node
{
public:
    virtual ~Node() noexcept = default;

    const std::string& GetId() const noexcept { return m_id; }

    std::size_t GetPinCount(PinDirection direction) const noexcept
    {
        return Pins(direction).size();
    }

    std::weak_ptr<Pin> GetPin(PinDirection direction, std::size_t index) const noexcept
    {
        const auto& pins = Pins(direction);
        return index < pins.size() ? pins[index] : nullptr;
    }

    std::span<const SettingDescriptor> GetSettingDescriptors() const noexcept;

    // E.g. "StartDelay:60,PumpOverrun:120", all or nothing. Settings that are left out keep their value.
    bool TryApplySettings(std::string_view settings) noexcept;
    std::string FormatSettings() const noexcept;

protected:
    std::vector<std::shared_ptr<Pin>> m_inputPins;
    std::vector<std::shared_ptr<Pin>> m_outputPins;

    void SetId(std::string_view id) noexcept
    {
        m_id = std::string(id);
    }

    void DefineSettings(std::span<const SettingDescriptor> descriptors) noexcept;
    float GetSetting(size_t index) const noexcept;

    // Called after settings were applied; for nodes that do not read them again by themselves
    virtual void OnSettingsChanged() noexcept {}

private:
    std::string m_id;
    std::span<const SettingDescriptor> m_settingDescriptors;
    std::vector<float> m_settingValues;

    const std::vector<std::shared_ptr<Pin>>& Pins(PinDirection direction) const noexcept
    {
        return direction == PinDirection::Input ? m_inputPins : m_outputPins;
    }
};
