#include "GroupFilter.h"

#include "DimmerFilter.h"
#include "LightFilter.h"
#include "SwitchFilter.h"

#include <PinFactory.h>

namespace
{
    // Not groups: they could contain each other
    constexpr FilterType MemberTypes[] = { FilterType::Switch, FilterType::Light, FilterType::Dimmer };
}

GroupFilter::GroupFilter(std::string_view id) noexcept
    : Filter(FilterType::Group, id)
    , m_memberOffOutputPin(PinFactory::CreateOutputPin<DigitalValue>())
    , m_memberFeedbackInputPin(PinFactory::CreateInputPin<DigitalValue>(this))
{
    m_inputPins = {
        PinFactory::CreateInputPin<DigitalValue>("Off", this)
    };

    m_outputPins = {
        PinFactory::CreateOutputPin<DigitalValue>("Any on")
    };

    DefineMemberTypes(MemberTypes);
}

void GroupFilter::LinkMember(const Filter& member) noexcept
{
    switch (member.GetType())
    {
        case FilterType::Switch: return Link(static_cast<const SwitchFilter&>(member));
        case FilterType::Light: return Link(static_cast<const LightFilter&>(member));
        case FilterType::Dimmer: return Link(static_cast<const DimmerFilter&>(member));
        default: return;
    }
}

template<typename TFilter>
void GroupFilter::Link(const TFilter& member) noexcept
{
    Pin::Connect(member.GetOffInputPin(), m_memberOffOutputPin);
    Pin::Connect(m_memberFeedbackInputPin, member.GetFeedbackOutputPin());
}

void GroupFilter::UnlinkMembers() noexcept
{
    for (const auto& pin : m_memberOffOutputPin->GetConnectedPins())
        Pin::Disconnect(pin, m_memberOffOutputPin);

    for (const auto& pin : m_memberFeedbackInputPin->GetConnectedPins())
        Pin::Disconnect(m_memberFeedbackInputPin, pin);
}

void GroupFilter::OnPinStateChanged(const Pin& pin) noexcept
{
    if (pin == OffInputPin())
        m_memberOffOutputPin->SetState(pin.GetState());
    else if (pin == m_memberFeedbackInputPin)
        AnyOnOutputPin()->SetState(pin.GetState());
}
