#pragma once

#include "BridgeEvent.h"

#include <Lock.h>

#include <cstddef>
#include <vector>

class EventQueue final
{
public:
    explicit EventQueue(size_t initialCapacity) noexcept;

    void Push(const BridgeEvent& event) noexcept;
    bool Contains(const BridgeEvent& event) const noexcept;
    bool TryPop(BridgeEvent& event) noexcept;

    size_t Count() const noexcept;
    size_t Capacity() const noexcept;

private:
    const Lock m_syncRoot;
    std::vector<BridgeEvent> m_events;
    size_t m_head = 0;
    size_t m_count = 0;

    void Grow() noexcept;
};
