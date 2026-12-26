#pragma once

#include <Filter.h>

#include "Availability.h"
#include "IEventBus.h"
#include "JsonEscape.h"

#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

struct StateMessage
{
    std::string Topic;
    std::string Payload;
    bool Retain = false;
};

class IDevice
{
public:
    virtual ~IDevice() noexcept = default;
    virtual std::string_view GetId() const noexcept = 0;

    virtual std::string BuildDiscoveryTopic() const noexcept = 0;
    virtual std::string BuildDiscoveryPayload() const noexcept = 0;
    virtual std::vector<StateMessage> BuildStateMessages() const noexcept = 0;

    virtual void SubscribeToStateChanges() noexcept = 0;
    virtual void ProcessCommand(std::string_view subtopic, std::string_view command) const noexcept = 0;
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
        , m_filter(filter)
        , m_eventBus(eventBus)
    {
    }

    std::string_view GetId() const noexcept override
    {
        return m_id;
    }

protected:
    std::string BuildTopic(std::string_view subtopic) const noexcept
    {
        return std::string("domo/dev/").append(m_id).append("/").append(subtopic);
    }

    std::string BuildDiscoveryTopicFor(std::string_view component) const noexcept
    {
        return std::string("homeassistant/").append(component).append("/").append(m_id).append("/config");
    }

    // The part of the discovery payload that is the same for every device. Ends with a comma, like BuildTopicProperty
    std::string BuildCommonProperties() const noexcept
    {
        return std::string("\"unique_id\": \"").append(m_id)
            .append("\",\"name\": null,\"device\": ").append(m_jsonDevice)
            .append(",\"availability\": [{\"topic\": \"").append(Availability::Topic)
            .append("\"},{\"topic\": \"").append(BuildTopic("availability"))
            .append("\"}],\"availability_mode\": \"all\",");
    }

    std::string BuildTopicProperty(std::string_view key, std::string_view subtopic) const noexcept
    {
        return std::string("\"").append(key).append("\": \"").append(BuildTopic(subtopic)).append("\",");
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
    const std::weak_ptr<TFilter> m_filter;
    const std::weak_ptr<IEventBus> m_eventBus;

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
