#include <unity.h>

#include <Filters/ClimateFilter.h>
#include <Filters/DimmerFilter.h>
#include <Filters/GroupFilter.h>
#include <Filters/LightFilter.h>
#include <Filters/SwitchFilter.h>
#include <PinFactory.h>

#include <memory>

void setUp(void)
{
}

void tearDown(void)
{
}

static void PressOff(const GroupFilter& group)
{
    group.GetOffInputPin().lock()->SetState(DigitalValue(true));
    group.GetOffInputPin().lock()->SetState(DigitalValue(false));
}

static bool IsAnyOn(const GroupFilter& group)
{
    return group.GetAnyOnOutputPin().lock()->GetStateAs<DigitalValue>();
}

static bool IsOn(const std::weak_ptr<Pin>& pin)
{
    return pin.lock()->GetStateAs<DigitalValue>();
}

void GroupFilter_Off_SwitchesOffEveryTypeOfMember()
{
    // Arrange
    LightFilter light;
    DimmerFilter dimmer;
    SwitchFilter switchFilter;
    GroupFilter group;
    group.LinkMember(light);
    group.LinkMember(dimmer);
    group.LinkMember(switchFilter);
    light.SetState(DigitalValue(true));
    dimmer.SetState(DimmerControlValue(60));
    switchFilter.SetState(DigitalValue(true));

    // Act
    PressOff(group);

    // Assert
    TEST_ASSERT_FALSE(IsOn(light.GetControlOutputPin()));
    TEST_ASSERT_EQUAL(0, dimmer.GetControlOutputPin().lock()->GetStateAs<DimmerControlValue>().GetPercentage());
    TEST_ASSERT_FALSE(IsOn(switchFilter.GetControlOutputPin()));
    TEST_ASSERT_FALSE(IsAnyOn(group));
}

void GroupFilter_Off_NeverSwitchesOn()
{
    // Arrange
    LightFilter light;
    GroupFilter group;
    group.LinkMember(light);

    // Act
    PressOff(group);
    PressOff(group);

    // Assert
    TEST_ASSERT_FALSE(IsOn(light.GetControlOutputPin()));
}

void GroupFilter_AnyOn_StaysOnUntilTheLastMemberIsOff()
{
    // Arrange
    LightFilter light;
    DimmerFilter dimmer;
    GroupFilter group;
    group.LinkMember(light);
    group.LinkMember(dimmer);
    TEST_ASSERT_FALSE(IsAnyOn(group));

    // Act & Assert
    light.SetState(DigitalValue(true));
    TEST_ASSERT_TRUE(IsAnyOn(group));

    dimmer.SetState(DimmerControlValue(1));
    light.SetState(DigitalValue(false));
    TEST_ASSERT_TRUE(IsAnyOn(group));

    dimmer.SetState(DimmerControlValue(0));
    TEST_ASSERT_FALSE(IsAnyOn(group));
}

void GroupFilter_MemberWithFeedback_AnyOnFollowsTheFeedback()
{
    // Arrange
    const auto module = PinFactory::CreateOutputPin<DigitalValue>();
    LightFilter light;
    Pin::Connect(light.GetFeedbackInputPin(), module);
    GroupFilter group;
    group.LinkMember(light);

    // Act
    module->SetState(DigitalValue(true));
    PressOff(group);

    // Assert
    TEST_ASSERT_FALSE(IsOn(light.GetControlOutputPin()));
    TEST_ASSERT_TRUE(IsAnyOn(group));

    module->SetState(DigitalValue(false));
    TEST_ASSERT_FALSE(IsAnyOn(group));
}

void GroupFilter_LinkMember_ThatIsOn_AnyOnIsOn()
{
    // Arrange
    LightFilter light;
    light.SetState(DigitalValue(true));
    GroupFilter group;

    // Act
    group.LinkMember(light);

    // Assert
    TEST_ASSERT_TRUE(IsAnyOn(group));
}

void GroupFilter_LinkMember_Twice_LinksOnce()
{
    // Arrange
    LightFilter light;
    GroupFilter group;

    // Act
    group.LinkMember(light);
    group.LinkMember(light);

    // Assert
    TEST_ASSERT_EQUAL(1, light.GetOffInputPin().lock()->GetConnectedPins().size());
    TEST_ASSERT_EQUAL(1, light.GetFeedbackOutputPin().lock()->GetConnectedPins().size());
}

void GroupFilter_LinkMember_OtherTypes_AreNotLinked()
{
    // Arrange
    ClimateFilter climate;
    GroupFilter other;
    GroupFilter group;

    // Act
    group.LinkMember(climate);
    group.LinkMember(other);

    // Assert
    TEST_ASSERT_FALSE(other.GetOffInputPin().lock()->IsConnected());
    TEST_ASSERT_FALSE(other.GetAnyOnOutputPin().lock()->IsConnected());
}

void GroupFilter_MemberIsDestroyed_NoLongerCounts()
{
    // Arrange
    GroupFilter group;
    auto light = std::make_unique<LightFilter>();
    group.LinkMember(*light);
    light->SetState(DigitalValue(true));
    TEST_ASSERT_TRUE(IsAnyOn(group));

    // Act
    light.reset();

    // Assert
    TEST_ASSERT_FALSE(IsAnyOn(group));
    PressOff(group);
}

void GroupFilter_IsDestroyed_LeavesItsMembersAlone()
{
    // Arrange
    LightFilter light;
    light.SetState(DigitalValue(true));
    auto group = std::make_unique<GroupFilter>();
    group->LinkMember(light);

    // Act
    group.reset();

    // Assert
    TEST_ASSERT_TRUE(IsOn(light.GetControlOutputPin()));
    TEST_ASSERT_FALSE(light.GetOffInputPin().lock()->IsConnected());
}

void GroupFilter_InTwoGroups_EitherSwitchesOff()
{
    // Arrange
    LightFilter light;
    GroupFilter downstairs;
    GroupFilter house;
    downstairs.LinkMember(light);
    house.LinkMember(light);

    // Act & Assert
    light.SetState(DigitalValue(true));
    TEST_ASSERT_TRUE(IsAnyOn(downstairs));
    TEST_ASSERT_TRUE(IsAnyOn(house));
    PressOff(downstairs);
    TEST_ASSERT_FALSE(IsAnyOn(house));

    light.SetState(DigitalValue(true));
    PressOff(house);
    TEST_ASSERT_FALSE(IsAnyOn(downstairs));
}

void GroupFilter_SetMembers_IgnoresSpacesEmptiesAndDuplicates()
{
    // Arrange
    GroupFilter group;

    // Act
    const bool result = group.TrySetMembers("one, two,,one,");

    // Assert
    TEST_ASSERT_TRUE(result);
    TEST_ASSERT_EQUAL_STRING("one,two", group.FormatMembers().c_str());
}

void GroupFilter_RemoveMember_KeepsTheOthers()
{
    // Arrange
    GroupFilter group;
    group.TrySetMembers("one,two,three");

    // Act & Assert
    TEST_ASSERT_TRUE(group.RemoveMember("two"));
    TEST_ASSERT_FALSE(group.RemoveMember("two"));
    TEST_ASSERT_EQUAL_STRING("one,three", group.FormatMembers().c_str());
}

void GroupFilter_SetMembers_OfAnotherTypeOfFilter_Fails()
{
    LightFilter light;

    TEST_ASSERT_FALSE(light.TrySetMembers("one"));
    TEST_ASSERT_TRUE(light.TrySetMembers(""));
    TEST_ASSERT_EQUAL_STRING("", light.FormatMembers().c_str());
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(GroupFilter_Off_SwitchesOffEveryTypeOfMember);
    RUN_TEST(GroupFilter_Off_NeverSwitchesOn);
    RUN_TEST(GroupFilter_AnyOn_StaysOnUntilTheLastMemberIsOff);
    RUN_TEST(GroupFilter_MemberWithFeedback_AnyOnFollowsTheFeedback);
    RUN_TEST(GroupFilter_LinkMember_ThatIsOn_AnyOnIsOn);
    RUN_TEST(GroupFilter_LinkMember_Twice_LinksOnce);
    RUN_TEST(GroupFilter_LinkMember_OtherTypes_AreNotLinked);
    RUN_TEST(GroupFilter_MemberIsDestroyed_NoLongerCounts);
    RUN_TEST(GroupFilter_IsDestroyed_LeavesItsMembersAlone);
    RUN_TEST(GroupFilter_InTwoGroups_EitherSwitchesOff);
    RUN_TEST(GroupFilter_SetMembers_IgnoresSpacesEmptiesAndDuplicates);
    RUN_TEST(GroupFilter_RemoveMember_KeepsTheOthers);
    RUN_TEST(GroupFilter_SetMembers_OfAnotherTypeOfFilter_Fails);

    return UNITY_END();
}
