#pragma once

#include <Devices/Device.h>
#include <string>
#include <vector>

class MockDevice : public IDevice
{
public:
    MockDevice(std::string_view id = "test-device") noexcept
        : m_id(id)
        , m_subscribeToStateChangesCount(0)
        , m_processCommandCount(0)
        , m_lastCommand("")
        , m_lastSubtopic("")
    {
    }

    std::string_view GetId() const noexcept override
    {
        return m_id;
    }

    std::string BuildDiscoveryTopic() const noexcept override
    {
        return "homeassistant/switch/" + m_id + "/config";
    }

    std::string BuildDiscoveryPayload() const noexcept override
    {
        return R"({"name":")" + m_id + R"(","command_topic":"domo/dev/)" + m_id + R"(/set"})";
    }

    std::vector<StateMessage> BuildStateMessages() const noexcept override
    {
        return {
            { .Topic = "domo/dev/" + m_id + "/state", .Payload = "ON", .Retain = true },
        };
    }

    void SubscribeToStateChanges() noexcept override
    {
        m_subscribeToStateChangesCount++;
    }

    void ProcessCommand(std::string_view subtopic, std::string_view command) const noexcept override
    {
        const_cast<MockDevice*>(this)->m_lastSubtopic = std::string(subtopic);
        const_cast<MockDevice*>(this)->m_lastCommand = std::string(command);
        const_cast<MockDevice*>(this)->m_processCommandCount++;
    }

    // Helper methods for testing
    int GetSubscribeToStateChangesCount() const noexcept
    {
        return m_subscribeToStateChangesCount;
    }

    int GetProcessCommandCount() const noexcept
    {
        return m_processCommandCount;
    }

    const std::string& GetLastCommand() const noexcept
    {
        return m_lastCommand;
    }

    const std::string& GetLastSubtopic() const noexcept
    {
        return m_lastSubtopic;
    }

private:
    std::string m_id;
    int m_subscribeToStateChangesCount;
    int m_processCommandCount;
    std::string m_lastCommand;
    std::string m_lastSubtopic;
};
