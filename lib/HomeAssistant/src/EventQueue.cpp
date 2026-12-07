#include "EventQueue.h"

EventQueue::EventQueue(size_t initialCapacity) noexcept
    : m_events(initialCapacity > 0 ? initialCapacity : 1)
{
}

void EventQueue::Push(const BridgeEvent& event) noexcept
{
    if (m_count == m_events.size())
        Grow();

    m_events[(m_head + m_count) % m_events.size()] = event;
    m_count++;
}

bool EventQueue::TryPop(BridgeEvent& event) noexcept
{
    if (m_count == 0)
        return false;

    event = m_events[m_head];
    m_head = (m_head + 1) % m_events.size();
    m_count--;
    return true;
}

void EventQueue::Grow() noexcept
{
    std::vector<BridgeEvent> events(m_events.size() * 2);
    for (size_t i = 0; i < m_count; i++)
        events[i] = m_events[(m_head + i) % m_events.size()];

    m_events = std::move(events);
    m_head = 0;
}
