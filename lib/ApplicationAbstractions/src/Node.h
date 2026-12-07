#pragma once

#include "Pin.h"

#include <memory>
#include <span>
#include <string>
#include <vector>

class Node
{
public:
    const std::string& GetId() const noexcept { return m_id; }

    std::span<const std::shared_ptr<Pin>> GetInputPins() const noexcept
    {
        return m_inputPins;
    }

    std::span<const std::shared_ptr<Pin>> GetOutputPins() const noexcept
    {
        return m_outputPins;
    }

protected:
    // The node owns its pins here, once. Derived classes index into these vectors instead of
    // keeping their own copies, which saved a heap block and 8 bytes per pin per node.
    std::vector<std::shared_ptr<Pin>> m_inputPins;
    std::vector<std::shared_ptr<Pin>> m_outputPins;

    void SetId(std::string_view id) noexcept
    {
        m_id = std::string(id);
    }

private:
    std::string m_id;
};
