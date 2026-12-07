#pragma once

#include <Node.h>

#include <memory>
#include <vector>

inline std::vector<std::weak_ptr<Pin>> GetPins(const Node& node, PinDirection direction)
{
    std::vector<std::weak_ptr<Pin>> pins;
    for (size_t i = 0; i < node.GetPinCount(direction); i++)
        pins.push_back(node.GetPin(direction, i));
    return pins;
}

inline std::vector<std::weak_ptr<Pin>> GetInputPins(const Node& node)
{
    return GetPins(node, PinDirection::Input);
}

inline std::vector<std::weak_ptr<Pin>> GetOutputPins(const Node& node)
{
    return GetPins(node, PinDirection::Output);
}
