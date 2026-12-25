#pragma once

#include <Filter.h>
#include <StaticList.h>

#include "Availability.h"
#include "IEventBus.h"
#include "JsonEscape.h"

#include <algorithm>
#include <memory>
#include <string>
#include <type_traits>

struct StateMessage; // Forward declaration
using StateMessageList = StaticList<StateMessage, 5>;

class IDevice
{
public:
    static constexpr size_t MaxDiscoveryPayloadSize = 1536;

    virtual ~IDevice() noexcept = default;
    virtual std::string_view GetId() const noexcept = 0;

    virtual bool BuildDiscoveryTopic(char* buffer, size_t bufferLength) const noexcept = 0;
    virtual bool BuildDiscoveryPayload(char* buffer, size_t bufferLength) const noexcept = 0;
    virtual bool BuildStateMessages(StateMessageList& out) const noexcept = 0;

    // Whether the modules that Home Assistant needs for this device answer. A module that is only a wall button or a
    // feedback LED of it does not count: without those, the device still works from Home Assistant.
    virtual bool IsAvailable() const noexcept = 0;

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
        , m_jsonDevice(DescribeDeviceAsJson(id, filter))
        , m_jsonAvailability(DescribeAvailabilityAsJson(id))
        , m_filter(filter)
        , m_eventBus(eventBus)
    {
    }

    std::string_view GetId() const noexcept override
    {
        return m_id;
    }

protected:
    std::string_view GetJsonDevice() const noexcept
    {
        return m_jsonDevice;
    }

    const char* GetJsonAvailability() const noexcept
    {
        return m_jsonAvailability.c_str();
    }

    static bool IsReachable(const std::weak_ptr<Pin>& filterPin) noexcept
    {
        const auto pin = filterPin.lock();
        if (!pin)
            return true;

        const auto connectedPins = pin->GetConnectedPins();
        return std::all_of(connectedPins.begin(), connectedPins.end(), [](const std::weak_ptr<Pin>& connectedPin)
        {
            const auto modulePin = connectedPin.lock();
            return !modulePin || modulePin->IsReachable();
        });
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
    const std::string m_jsonDevice;
    const std::string m_jsonAvailability;
    const std::weak_ptr<TFilter> m_filter;
    const std::weak_ptr<IEventBus> m_eventBus;

    static std::string DescribeAvailabilityAsJson(std::string_view id) noexcept
    {
        return std::string("\"availability\": [{\"topic\": \"").append(Availability::Topic)
            .append("\"},{\"topic\": \"").append(Availability::BuildDeviceTopic(id))
            .append("\"}],\"availability_mode\": \"all\"");
    }

    static std::string DescribeDeviceAsJson(std::string_view id, const std::weak_ptr<TFilter>& filter) noexcept
    {
        const auto filterPtr = filter.lock();
        if (!filterPtr)
            return "{}";

        return std::string("{\"identifiers\": [\"domotech_").append(id)
            .append("\"], \"name\": \"").append(JsonEscape(filterPtr->GetName()))
            .append("\", \"manufacturer\": \"Domotech\", \"model\": \"").append(GetFilterTypeName(filterPtr->GetType()))
            .append("\"}");
    }
};
