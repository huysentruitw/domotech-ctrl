#pragma once

#include <Filter.h>
#include <StaticList.h>

#include "IEventBus.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <string>
#include <type_traits>

struct StateMessage; // Forward declaration
using StateMessageList = StaticList<StateMessage, 2>;

class IDevice
{
public:
    virtual ~IDevice() noexcept = default;
    virtual std::string_view GetId() const noexcept = 0;

    virtual bool BuildDiscoveryTopic(char* buffer, size_t bufferLength) const noexcept = 0;
    virtual bool BuildDiscoveryPayload(char* buffer, size_t bufferLength) const noexcept = 0;
    virtual bool BuildStateMessages(StateMessageList& out) const noexcept = 0;

    virtual void SubscribeToStateChanges() noexcept = 0;
    virtual void ProcessCommand(std::string_view subtopic, std::string_view command) const noexcept = 0;
};

struct StateMessage
{
    char Topic[64];
    char Payload[64];
    bool Retain;
};

template<class T, class U>
concept Derived = std::is_base_of_v<U, T>;

template<Derived<Filter> TFilter>
class Device : public IDevice
{
public:
    Device(std::string_view id, const std::weak_ptr<TFilter>& filter, const std::weak_ptr<IEventBus>& eventBus) noexcept
        : m_id(id)
        , m_filter(filter)
        , m_eventBus(eventBus)
    {
    }

    std::string_view GetId() const noexcept override
    {
        return m_id;
    }

protected:
    std::shared_ptr<TFilter> TryGetFilter() const noexcept
    {
        return m_filter.lock();
    }

    std::shared_ptr<IEventBus> TryGetEventBus() const noexcept
    {
        return m_eventBus.lock();
    }

    // Ask the bridge to publish this device's current state (built later via BuildStateMessages)
    void EnqueuePublishState() const noexcept
    {
        auto eventBus = TryGetEventBus();
        if (!eventBus)
            return;

        BridgeEvent event{};
        event.Type = BridgeEvent::Type::PublishState;
        event.IdLength = static_cast<uint8_t>(std::min(m_id.length(), sizeof(event.Id)));
        memcpy(event.Id, m_id.data(), event.IdLength);
        eventBus->EnqueueEvent(event);
    }

private:
    const std::string m_id;
    const std::weak_ptr<TFilter> m_filter;
    const std::weak_ptr<IEventBus> m_eventBus;
};
