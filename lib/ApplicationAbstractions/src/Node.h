#pragma once

#include "Pin.h"

#include <cstddef>
#include <memory>
#include <string>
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

protected:
    std::vector<std::shared_ptr<Pin>> m_inputPins;
    std::vector<std::shared_ptr<Pin>> m_outputPins;

    void SetId(std::string_view id) noexcept
    {
        m_id = std::string(id);
    }

private:
    std::string m_id;

    const std::vector<std::shared_ptr<Pin>>& Pins(PinDirection direction) const noexcept
    {
        return direction == PinDirection::Input ? m_inputPins : m_outputPins;
    }
};
