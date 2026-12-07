#pragma once

#include <cstdint>

// Copied by value through the FreeRTOS event queue, so keep it small: every queue slot and every
// event built on a stack costs sizeof(BridgeEvent).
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

    union
    {
        char Id[32];        // For CompleteDeviceRegistration, UnregisterDevice, PublishState
        char Topic[64];     // For MqttData
    };

    char Payload[16];       // For MqttData (device commands are short: ON, CLOSE, 100, ...)
};
