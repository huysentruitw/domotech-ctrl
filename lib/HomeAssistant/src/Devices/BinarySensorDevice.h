#pragma once

#include <Filters/DigitalPassthroughFilter.h>
#include <IPinObserver.h>
#include <Pin.h>

#include "Device.h"

#include <memory>
#include <string>
#include <vector>

class BinarySensorDevice final : public Device<DigitalPassthroughFilter>, private IPinObserver
{
public:
    BinarySensorDevice(std::string_view id, const std::weak_ptr<DigitalPassthroughFilter>& filter, const std::weak_ptr<IEventBus>& eventBus) noexcept;

    std::string BuildDiscoveryTopic() const noexcept override;
    std::string BuildDiscoveryPayload() const noexcept override;
    std::vector<StateMessage> BuildStateMessages() const noexcept override;

    void SubscribeToStateChanges() noexcept override;
    void ProcessCommand(std::string_view subtopic, std::string_view command) const noexcept override;

private:
    mutable std::shared_ptr<Pin> m_tap;

    void OnPinStateChanged(const Pin& pin) noexcept override;
};
