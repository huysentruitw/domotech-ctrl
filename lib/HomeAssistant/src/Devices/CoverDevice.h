#pragma once

#include <Filters/ShutterFilter.h>
#include <IPinObserver.h>
#include <Pin.h>

#include "Device.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class CoverDevice final : public Device<ShutterFilter>, private IPinObserver
{
public:
    CoverDevice(std::string_view id, const std::weak_ptr<ShutterFilter>& filter, const std::weak_ptr<IEventBus>& eventBus) noexcept;

    std::string BuildDiscoveryTopic() const noexcept override;
    std::string BuildDiscoveryPayload() const noexcept override;
    std::vector<StateMessage> BuildStateMessages() const noexcept override;

    void SubscribeToStateChanges() noexcept override;
    void ProcessCommand(std::string_view subtopic, std::string_view command) const noexcept override;

private:
    mutable std::shared_ptr<Pin> m_tapOpen;
    mutable std::shared_ptr<Pin> m_tapClose;

    static std::optional<uint8_t> ParsePercentage(std::string_view value) noexcept;

    void OnPinStateChanged(const Pin& pin) noexcept override;
};
