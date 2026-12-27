#include "GroupFilter.h"

#include "DimmerFilter.h"
#include "LightFilter.h"
#include "SwitchFilter.h"

#include <PinFactory.h>

namespace
{
    // Not groups: they could contain each other
    constexpr FilterType MemberTypes[] = { FilterType::Switch, FilterType::Light, FilterType::Dimmer };

    struct MemberPins
    {
        std::weak_ptr<Pin> OffInput;
        std::weak_ptr<Pin> FeedbackOutput;
    };

    template<typename TFilter>
    MemberPins GetPinsOf(const Filter& member) noexcept
    {
        const auto& filter = static_cast<const TFilter&>(member);
        return { .OffInput = filter.GetOffInputPin(), .FeedbackOutput = filter.GetFeedbackOutputPin() };
    }

    // No pins for a type that cannot be a member; connecting them does nothing
    MemberPins GetMemberPins(const Filter& member) noexcept
    {
        switch (member.GetType())
        {
            case FilterType::Switch: return GetPinsOf<SwitchFilter>(member);
            case FilterType::Light: return GetPinsOf<LightFilter>(member);
            case FilterType::Dimmer: return GetPinsOf<DimmerFilter>(member);
            default: return {};
        }
    }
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
    const auto pins = GetMemberPins(member);
    Pin::Connect(pins.OffInput, m_memberOffOutputPin);
    Pin::Connect(m_memberFeedbackInputPin, pins.FeedbackOutput);
}

void GroupFilter::UnlinkMember(const Filter& member) noexcept
{
    const auto pins = GetMemberPins(member);
    Pin::Disconnect(pins.OffInput, m_memberOffOutputPin);
    Pin::Disconnect(m_memberFeedbackInputPin, pins.FeedbackOutput);
}

void GroupFilter::OnPinStateChanged(const Pin& pin) noexcept
{
    if (pin == OffInputPin())
        m_memberOffOutputPin->SetState(pin.GetState());
    else if (pin == m_memberFeedbackInputPin)
        AnyOnOutputPin()->SetState(pin.GetState());
}
