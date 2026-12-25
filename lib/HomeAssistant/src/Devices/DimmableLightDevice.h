#pragma once

#include <Filters/DimmerFilter.h>
#include <IPinObserver.h>
#include <Pin.h>

#include "Device.h"

#include <memory>

class DimmableLightDevice final : public Device<DimmerFilter>, private IPinObserver
{
public:
    DimmableLightDevice(std::string_view id, const std::weak_ptr<DimmerFilter>& filter, const std::weak_ptr<IEventBus>& eventBus) noexcept;

    bool BuildDiscoveryTopic(char* buffer, size_t bufferLength) const noexcept override;
    bool BuildDiscoveryPayload(char* buffer, size_t bufferLength) const noexcept override;
    bool BuildStateMessages(StateMessageList& list) const noexcept override;

    bool IsAvailable() const noexcept override;

    void SubscribeToStateChanges() noexcept override;
    void ProcessCommand(std::string_view subtopic, std::string_view command) const noexcept override;

private:
    mutable std::shared_ptr<Pin> m_tap;

    void OnPinStateChanged(const Pin& pin) noexcept override;
    static uint8_t ParsePercentage(std::string_view value) noexcept;
};
