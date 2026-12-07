#pragma once

#include "BridgeEvent.h"

class IEventBus
{
public:
    virtual ~IEventBus() noexcept = default;

    // Returns false when the event could not be queued (queue full); it is then dropped.
    // Never blocks indefinitely, so it is safe to call while holding locks.
    virtual bool EnqueueEvent(const BridgeEvent& event) noexcept = 0;
};
