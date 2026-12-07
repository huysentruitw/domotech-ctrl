#pragma once

#include "BridgeEvent.h"

#include <cstddef>
#include <vector>

class EventQueue final
{
public:
    explicit EventQueue(size_t initialCapacity) noexcept;

    void Push(const BridgeEvent& event) noexcept;
    bool TryPop(BridgeEvent& event) noexcept;

    size_t Count() const noexcept { return m_count; }
    size_t Capacity() const noexcept { return m_events.size(); }

private:
    std::vector<BridgeEvent> m_events;
    size_t m_head = 0;
    size_t m_count = 0;

    void Grow() noexcept;
};
