#pragma once

#include <cstdint>

struct BridgeEvent
{
    enum class Type : uint8_t {
        MqttConnected,
        MqttData,
        CompleteDeviceRegistration,
        UnregisterDevice,
        PublishNextDiscovery,
        PublishState,
        Shutdown,
    } Type;

    uint8_t IdLength;       // For CompleteDeviceRegistration, UnregisterDevice, PublishState
    uint8_t TopicLength;    // For MqttData
    uint8_t PayloadLength;  // For MqttData

    char Id[32];            // For CompleteDeviceRegistration, UnregisterDevice, PublishState
    char Topic[64];         // For MqttData
    char Payload[16];       // For MqttData
};
