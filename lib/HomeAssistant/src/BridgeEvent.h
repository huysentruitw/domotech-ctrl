#pragma once

#include <Pin.h>

#include <cstddef>

struct BridgeEvent
{
    enum class Type {
        MqttConnected,
        MqttData,
        CompleteDeviceRegistration,
        UnregisterDevice,
        PublishNextDiscovery,
        PublishState,
        Shutdown,
    } Type;

    char Id[32];            // For CompleteDeviceRegistration, UnregisterDevice
    size_t IdLength;        // For CompleteDeviceRegistration, UnregisterDevice

    char Topic[64];         // For MqttData, PublishState & UnregisterDevice (discovery topic)
    size_t TopicLength;     // For MqttData, PublishState & UnregisterDevice
    char Payload[64];       // For MqttData & PublishState
    size_t PayloadLength;   // For MqttData & PublishState

    bool Retain;            // For PublishState
};
