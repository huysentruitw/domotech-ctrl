#pragma once

#include <Filters/TemperatureSensorFilter.h>
#include <IPinObserver.h>
#include <Pin.h>

#include "Device.h"

#include <memory>
#include <string>
#include <vector>

class TemperatureSensorDevice final : public Device<TemperatureSensorFilter>, private IPinObserver
{
public:
    TemperatureSensorDevice(std::string_view id, const std::weak_ptr<TemperatureSensorFilter>& filter, const std::weak_ptr<IEventBus>& eventBus) noexcept;

    std::string BuildDiscoveryTopic() const noexcept override;
    std::string BuildDiscoveryPayload() const noexcept override;
    std::vector<StateMessage> BuildStateMessages() const noexcept override;

    void SubscribeToStateChanges() noexcept override;
    void ProcessCommand(std::string_view subtopic, std::string_view command) const noexcept override;

private:
    std::shared_ptr<Pin> m_tap;

    void OnPinStateChanged(const Pin& pin) noexcept override;
};
