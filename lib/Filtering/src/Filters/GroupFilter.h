#pragma once

#include <IPinObserver.h>

#include "Filter.h"

#include <memory>

// Switches off all its members at once, and tells whether any of them is on. It works through the pins of the members and
// never drives a module itself: the highest value wins there, so it could not switch anything off
class GroupFilter final : public Filter, private IPinObserver
{
public:
    GroupFilter(std::string_view id = {}) noexcept;

    // Does nothing for a member that is linked already. A link ends by itself when the member is destroyed
    void LinkMember(const Filter& member) noexcept;
    void UnlinkMembers() noexcept;

    std::weak_ptr<Pin> GetOffInputPin() const noexcept { return OffInputPin(); }
    std::weak_ptr<Pin> GetAnyOnOutputPin() const noexcept { return AnyOnOutputPin(); }

private:
    const std::shared_ptr<Pin>& OffInputPin() const noexcept { return m_inputPins[0]; }
    const std::shared_ptr<Pin>& AnyOnOutputPin() const noexcept { return m_outputPins[0]; }

    // Not in the lists of pins, as only members connect to them
    const std::shared_ptr<Pin> m_memberOffOutputPin;
    const std::shared_ptr<Pin> m_memberFeedbackInputPin;

    template<typename TFilter> void Link(const TFilter& member) noexcept;
    void OnPinStateChanged(const Pin& pin) noexcept override;
};
