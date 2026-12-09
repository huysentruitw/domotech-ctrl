#pragma once

#include <Filter.h>
#include <StaticList.h>

#include "IEventBus.h"
#include "JsonEscape.h"

#include <memory>
#include <string>
#include <type_traits>

struct StateMessage; // Forward declaration
using StateMessageList = StaticList<StateMessage, 5>;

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
        , m_jsonName(EscapedNameOf(filter))
        , m_filter(filter)
        , m_eventBus(eventBus)
    {
    }

    std::string_view GetId() const noexcept override
    {
        return m_id;
    }

protected:
    std::string_view GetJsonName() const noexcept
    {
        return m_jsonName;
    }

    std::shared_ptr<TFilter> TryGetFilter() const noexcept
    {
        return m_filter.lock();
    }

    void EnqueuePublishState() const noexcept
    {
        // A queued PublishState publishes the state as it is when processed
        const auto event = BridgeEvent::PublishState(m_id);
        if (auto eventBus = m_eventBus.lock(); eventBus && !eventBus->IsQueued(event))
            eventBus->EnqueueEvent(event);
    }

private:
    const std::string m_id;
    const std::string m_jsonName;
    const std::weak_ptr<TFilter> m_filter;
    const std::weak_ptr<IEventBus> m_eventBus;

    static std::string EscapedNameOf(const std::weak_ptr<TFilter>& filter) noexcept
    {
        const auto filterPtr = filter.lock();
        return filterPtr ? JsonEscape(filterPtr->GetName()) : std::string();
    }
};
