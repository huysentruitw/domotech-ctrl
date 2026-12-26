#pragma once

#include <Filters/ClimateFilter.h>
#include <IPinObserver.h>
#include <Pin.h>

#include "Device.h"

#include <memory>
#include <string>
#include <vector>

class ClimateDevice final : public Device<ClimateFilter>, private IPinObserver
{
public:
    ClimateDevice(std::string_view id, const std::weak_ptr<ClimateFilter>& filter, const std::weak_ptr<IEventBus>& eventBus) noexcept;

    std::string BuildDiscoveryTopic() const noexcept override;
    std::string BuildDiscoveryPayload() const noexcept override;
    std::vector<StateMessage> BuildStateMessages() const noexcept override;

    void SubscribeToStateChanges() noexcept override;
    void ProcessCommand(std::string_view subtopic, std::string_view command) const noexcept override;

private:
    std::shared_ptr<Pin> m_tap;

    void OnPinStateChanged(const Pin& pin) noexcept override;
};
