#include <unity.h>
#include <memory>

#include <Filters/SwitchFilter.h>
#include <PinFactory.h>
#include "../../Mocks/MockFilterStateStore.h"

namespace
{
    struct TimedSwitch
    {
        SwitchFilter filter;
        std::shared_ptr<Pin> toggle = filter.GetToggleInputPin().lock();
        std::shared_ptr<Pin> on = filter.GetOnInputPin().lock();
        std::shared_ptr<Pin> off = filter.GetOffInputPin().lock();

        explicit TimedSwitch(std::string_view settings = "OnDuration:10") { TEST_ASSERT_TRUE(filter.TryApplySettings(settings)); }

        void Pulse(const std::shared_ptr<Pin>& pin)
        {
            pin->SetState(DigitalValue(true));
            pin->SetState(DigitalValue(false));
        }

        void Wait(int hundredsOfMs)
        {
            for (int i = 0; i < hundredsOfMs; i++)
                filter.Every100Ms();
        }

        bool IsOn() const { return filter.GetControlOutputPin().lock()->GetStateAs<DigitalValue>(); }
    };
}

void setUp(void)
{
    // Setup for each test
}

void tearDown(void)
{
    // Cleanup after each test
}

void SwitchFilter_Constructor_CreatesPins()
{
    // Arrange
    SwitchFilter filter;

    // Act
    // Assert
    TEST_ASSERT_EQUAL(4, filter.GetPinCount(PinDirection::Input));
    TEST_ASSERT_EQUAL(2, filter.GetPinCount(PinDirection::Output));

    auto togglePin = filter.GetPin(PinDirection::Input, 0).lock();
    auto feedbackInputPin = filter.GetPin(PinDirection::Input, 1).lock();
    auto onPin = filter.GetPin(PinDirection::Input, 2).lock();
    auto offPin = filter.GetPin(PinDirection::Input, 3).lock();
    auto controlPin = filter.GetPin(PinDirection::Output, 0).lock();
    auto feedbackOutputPin = filter.GetPin(PinDirection::Output, 1).lock();

    TEST_ASSERT_NOT_NULL(togglePin.get());
    TEST_ASSERT_NOT_NULL(feedbackInputPin.get());
    TEST_ASSERT_NOT_NULL(onPin.get());
    TEST_ASSERT_NOT_NULL(offPin.get());
    TEST_ASSERT_NOT_NULL(controlPin.get());
    TEST_ASSERT_NOT_NULL(feedbackOutputPin.get());

    TEST_ASSERT_EQUAL(DigitalValue(false), togglePin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackInputPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), onPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), offPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackOutputPin->GetStateAs<DigitalValue>());
}

void SwitchFilter_ToggleInput_ChangesControlOutput()
{
    // Arrange
    SwitchFilter filter;

    auto togglePin = filter.GetPin(PinDirection::Input, 0).lock();
    auto controlPin = filter.GetPin(PinDirection::Output, 0).lock();
    auto feedbackOutputPin = filter.GetPin(PinDirection::Output, 1).lock();

    // Act: Set toggle input to true
    togglePin->SetState(DigitalValue(true));

    // Assert: Control & feedback output should now be true
    TEST_ASSERT_EQUAL(DigitalValue(true), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(true), feedbackOutputPin->GetStateAs<DigitalValue>());

    // Act: Set toggle input to false
    togglePin->SetState(DigitalValue(false));

    // Assert: Control & feedback output should still be true
    TEST_ASSERT_EQUAL(DigitalValue(true), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(true), feedbackOutputPin->GetStateAs<DigitalValue>());

    // Act: Set toggle input to true again
    togglePin->SetState(DigitalValue(true));

    // Assert: Control & feedback output should now be false
    TEST_ASSERT_EQUAL(DigitalValue(false), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackOutputPin->GetStateAs<DigitalValue>());

    // Act: Set toggle input to false again
    togglePin->SetState(DigitalValue(false));

    // Assert: Control & feedback output should still be false
    TEST_ASSERT_EQUAL(DigitalValue(false), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackOutputPin->GetStateAs<DigitalValue>());
}

void SwitchFilter_FeedbackInput_ForwardsToFeedbackOutput()
{
    // Arrange
    SwitchFilter filter;

    auto togglePin = filter.GetPin(PinDirection::Input, 0).lock();
    auto feedbackInputPin = filter.GetPin(PinDirection::Input, 1).lock();
    auto feedbackOutputPin = filter.GetPin(PinDirection::Output, 1).lock();

    auto testFeedbackPin = PinFactory::CreateOutputPin<DigitalValue>();
    Pin::Connect(feedbackInputPin, testFeedbackPin);

    // Assert: Initial state of feedback output is false
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackOutputPin->GetStateAs<DigitalValue>());

    // Act & Assert: Toggle filter does not change feedback output because feedback input is connected
    togglePin->SetState(DigitalValue(true));
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackOutputPin->GetStateAs<DigitalValue>());

    // Act & Assert: On feedback true, feedback input is forwarded to feedback output
    testFeedbackPin->SetState(DigitalValue(true));
    TEST_ASSERT_EQUAL(DigitalValue(true), feedbackOutputPin->GetStateAs<DigitalValue>());

    // Act & Assert: On feedback false, feedback input is forwarded to feedback output
    testFeedbackPin->SetState(DigitalValue(false));
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackOutputPin->GetStateAs<DigitalValue>());
}

void SwitchFilter_OnInput_SwitchesOnAndStaysOn()
{
    // Arrange
    SwitchFilter filter;

    auto onPin = filter.GetOnInputPin().lock();
    auto controlPin = filter.GetControlOutputPin().lock();
    auto feedbackOutputPin = filter.GetFeedbackOutputPin().lock();

    // Act & Assert: A pulse switches on, its end changes nothing
    onPin->SetState(DigitalValue(true));
    TEST_ASSERT_EQUAL(DigitalValue(true), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(true), feedbackOutputPin->GetStateAs<DigitalValue>());

    onPin->SetState(DigitalValue(false));
    TEST_ASSERT_EQUAL(DigitalValue(true), controlPin->GetStateAs<DigitalValue>());

    // Act & Assert: A second pulse keeps it on
    onPin->SetState(DigitalValue(true));
    TEST_ASSERT_EQUAL(DigitalValue(true), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(true), feedbackOutputPin->GetStateAs<DigitalValue>());
}

void SwitchFilter_OffInput_SwitchesOffAndStaysOff()
{
    // Arrange
    SwitchFilter filter;
    filter.SetState(DigitalValue(true));

    auto offPin = filter.GetOffInputPin().lock();
    auto controlPin = filter.GetControlOutputPin().lock();
    auto feedbackOutputPin = filter.GetFeedbackOutputPin().lock();

    // Act & Assert: A pulse switches off, its end changes nothing
    offPin->SetState(DigitalValue(true));
    TEST_ASSERT_EQUAL(DigitalValue(false), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackOutputPin->GetStateAs<DigitalValue>());

    offPin->SetState(DigitalValue(false));
    TEST_ASSERT_EQUAL(DigitalValue(false), controlPin->GetStateAs<DigitalValue>());

    // Act & Assert: A second pulse keeps it off
    offPin->SetState(DigitalValue(true));
    TEST_ASSERT_EQUAL(DigitalValue(false), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackOutputPin->GetStateAs<DigitalValue>());
}

void SwitchFilter_OnAndOffInputsHeld_LastPulseWins()
{
    // Arrange
    SwitchFilter filter;

    auto togglePin = filter.GetToggleInputPin().lock();
    auto onPin = filter.GetOnInputPin().lock();
    auto offPin = filter.GetOffInputPin().lock();
    auto controlPin = filter.GetControlOutputPin().lock();

    // Act & Assert: Off wins while the on input is still held
    onPin->SetState(DigitalValue(true));
    offPin->SetState(DigitalValue(true));
    TEST_ASSERT_EQUAL(DigitalValue(false), controlPin->GetStateAs<DigitalValue>());

    // Act & Assert: Releasing the off input does not switch back on
    offPin->SetState(DigitalValue(false));
    TEST_ASSERT_EQUAL(DigitalValue(false), controlPin->GetStateAs<DigitalValue>());

    // Act & Assert: The toggle input still works while the on input is held
    togglePin->SetState(DigitalValue(true));
    TEST_ASSERT_EQUAL(DigitalValue(true), controlPin->GetStateAs<DigitalValue>());
}

void SwitchFilter_OnAndOffInputs_FeedbackConnected_WaitForFeedback()
{
    // Arrange
    SwitchFilter filter;

    auto onPin = filter.GetOnInputPin().lock();
    auto offPin = filter.GetOffInputPin().lock();
    auto controlPin = filter.GetControlOutputPin().lock();
    auto feedbackOutputPin = filter.GetFeedbackOutputPin().lock();

    auto testFeedbackPin = PinFactory::CreateOutputPin<DigitalValue>();
    Pin::Connect(filter.GetFeedbackInputPin(), testFeedbackPin);

    // Act & Assert: On changes the control output, the feedback output follows the feedback input
    onPin->SetState(DigitalValue(true));
    TEST_ASSERT_EQUAL(DigitalValue(true), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackOutputPin->GetStateAs<DigitalValue>());

    testFeedbackPin->SetState(DigitalValue(true));
    TEST_ASSERT_EQUAL(DigitalValue(true), feedbackOutputPin->GetStateAs<DigitalValue>());

    // Act & Assert: Same for off
    offPin->SetState(DigitalValue(true));
    TEST_ASSERT_EQUAL(DigitalValue(false), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(true), feedbackOutputPin->GetStateAs<DigitalValue>());

    testFeedbackPin->SetState(DigitalValue(false));
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackOutputPin->GetStateAs<DigitalValue>());
}

void SwitchFilter_Timer_SwitchesOffAfterOnDuration()
{
    // Arrange
    TimedSwitch timed;

    // Act & Assert
    timed.Pulse(timed.on);
    timed.Wait(99);
    TEST_ASSERT_TRUE(timed.IsOn());

    timed.Wait(1);
    TEST_ASSERT_FALSE(timed.IsOn());
    TEST_ASSERT_EQUAL(DigitalValue(false), timed.filter.GetFeedbackOutputPin().lock()->GetStateAs<DigitalValue>());
}

void SwitchFilter_Timer_DefaultSettings_StaysOn()
{
    // Arrange
    TimedSwitch timed("");

    // Act & Assert
    timed.Pulse(timed.on);
    timed.Wait(100000);
    TEST_ASSERT_TRUE(timed.IsOn());
}

void SwitchFilter_Timer_NextPulse_RestartsTime()
{
    // Arrange
    TimedSwitch timed;

    // Act & Assert
    timed.Pulse(timed.on);
    timed.Wait(60);
    timed.Pulse(timed.on);
    timed.Wait(99);
    TEST_ASSERT_TRUE(timed.IsOn());

    timed.Wait(1);
    TEST_ASSERT_FALSE(timed.IsOn());
}

void SwitchFilter_Timer_OnInputHeld_TimeStartsOnRelease()
{
    // Arrange
    TimedSwitch timed;

    // Act & Assert
    timed.on->SetState(DigitalValue(true));
    timed.Wait(500);
    TEST_ASSERT_TRUE(timed.IsOn());

    timed.on->SetState(DigitalValue(false));
    timed.Wait(99);
    TEST_ASSERT_TRUE(timed.IsOn());

    timed.Wait(1);
    TEST_ASSERT_FALSE(timed.IsOn());
}

void SwitchFilter_Timer_SwitchedOnByHand_IgnoresOnInput()
{
    // Arrange
    TimedSwitch timed;

    // Act & Assert
    timed.Pulse(timed.toggle);
    timed.Pulse(timed.on);
    timed.Wait(500);
    TEST_ASSERT_TRUE(timed.IsOn());
}

void SwitchFilter_Timer_SetStateOnWhileRunning_StaysOn()
{
    // Arrange
    TimedSwitch timed;

    // Act & Assert
    timed.Pulse(timed.on);
    timed.filter.SetState(DigitalValue(true));
    timed.Wait(500);
    TEST_ASSERT_TRUE(timed.IsOn());
}

void SwitchFilter_Timer_SwitchedOffWhileRunning_StopsTimer()
{
    // Arrange
    TimedSwitch timed;

    // Act & Assert
    // Without stopping, the old timer would switch off what is switched on by hand afterwards
    for (const auto& pin : { timed.off, timed.toggle })
    {
        timed.Pulse(timed.on);
        timed.Wait(50);
        timed.Pulse(pin);
        TEST_ASSERT_FALSE(timed.IsOn());

        timed.Pulse(timed.toggle);
        timed.Wait(500);
        TEST_ASSERT_TRUE(timed.IsOn());

        timed.Pulse(timed.off);
    }
}

void SwitchFilter_Timer_FeedbackConnected_SwitchesOffAndStopsWithFeedback()
{
    // Arrange
    TimedSwitch timed;

    // Act & Assert
    auto feedback = PinFactory::CreateOutputPin<DigitalValue>();
    Pin::Connect(timed.filter.GetFeedbackInputPin(), feedback);

    // The feedback of the module does not stop the timer
    timed.Pulse(timed.on);
    feedback->SetState(DigitalValue(true));
    timed.Wait(100);
    TEST_ASSERT_FALSE(timed.IsOn());
    feedback->SetState(DigitalValue(false));

    // Switched off and on again at the module itself: the old timer no longer runs
    timed.Pulse(timed.on);
    feedback->SetState(DigitalValue(true));
    timed.Wait(50);
    feedback->SetState(DigitalValue(false));
    feedback->SetState(DigitalValue(true));
    timed.Wait(500);
    TEST_ASSERT_TRUE(timed.IsOn());
}

void SwitchFilter_GetPin_ReturnsPinByDirectionAndIndex()
{
    // Arrange
    SwitchFilter filter;

    // Act & Assert
    TEST_ASSERT_EQUAL(4, filter.GetPinCount(PinDirection::Input));
    TEST_ASSERT_EQUAL(2, filter.GetPinCount(PinDirection::Output));
    TEST_ASSERT_TRUE(filter.GetPin(PinDirection::Input, 0).lock() == filter.GetToggleInputPin().lock());
    TEST_ASSERT_TRUE(filter.GetPin(PinDirection::Input, 2).lock() == filter.GetOnInputPin().lock());
    TEST_ASSERT_TRUE(filter.GetPin(PinDirection::Input, 3).lock() == filter.GetOffInputPin().lock());
    TEST_ASSERT_TRUE(filter.GetPin(PinDirection::Output, 1).lock() == filter.GetFeedbackOutputPin().lock());
}

void SwitchFilter_GetPin_OutOfRange_ReturnsEmpty()
{
    // Arrange
    SwitchFilter filter;

    // Act & Assert
    TEST_ASSERT_TRUE(filter.GetPin(PinDirection::Input, 4).expired());
    TEST_ASSERT_TRUE(filter.GetPin(PinDirection::Output, 2).expired());
}

static void WaitTicks(SwitchFilter& filter, int ticks)
{
    for (auto i = 0; i < ticks; i++)
        filter.Every100Ms();
}

static void PulseOn(SwitchFilter& filter)
{
    auto onPin = filter.GetOnInputPin().lock();
    onPin->SetState(DigitalValue(true));
    onPin->SetState(DigitalValue(false));
}

static bool IsSwitchedOn(const SwitchFilter& filter)
{
    return filter.GetControlOutputPin().lock()->GetStateAs<DigitalValue>();
}

void SwitchFilter_State_IsSavedWhenTheTimerStartsAndStops()
{
    // Arrange
    MockFilterStateStore store;
    SwitchFilter filter("hall", &store);
    TEST_ASSERT_TRUE(filter.TryApplySettings("OnDuration:60"));

    // Act & Assert: not at once
    PulseOn(filter);
    WaitTicks(filter, SwitchFilter::SaveDelayIn100Ms - 1);
    TEST_ASSERT_EQUAL(0, store.Saves);
    WaitTicks(filter, 1);
    TEST_ASSERT_EQUAL(1, store.Saves);
    TEST_ASSERT_EQUAL_STRING("[State]\nOnTimer=Running\n", store.States["hall"].c_str());

    // Act & Assert: more motion restarts the time, which is nothing new
    for (auto i = 0; i < 20; i++)
    {
        PulseOn(filter);
        WaitTicks(filter, 100);
    }
    TEST_ASSERT_EQUAL(1, store.Saves);

    // Act & Assert: the time is over
    WaitTicks(filter, 700);
    TEST_ASSERT_FALSE(IsSwitchedOn(filter));
    TEST_ASSERT_EQUAL(2, store.Saves);
    TEST_ASSERT_EQUAL_STRING("[State]\nOnTimer=Stopped\n", store.States["hall"].c_str());
}

void SwitchFilter_State_IsNotSavedWithoutATimer()
{
    // Arrange
    MockFilterStateStore store;
    SwitchFilter filter("hall", &store);

    // Act
    PulseOn(filter);
    WaitTicks(filter, 100);
    filter.SetState(DigitalValue(false));
    WaitTicks(filter, 100);

    // Assert
    TEST_ASSERT_EQUAL(0, store.Saves);
}

void SwitchFilter_State_RunningTimer_NoFeedback_SwitchesOnAndOffAgain()
{
    // Arrange
    MockFilterStateStore store;
    store.States["hall"] = "[State]\nOnTimer=Running\n";
    SwitchFilter filter("hall", &store);
    TEST_ASSERT_TRUE(filter.TryApplySettings("OnDuration:10"));

    // Act & Assert
    WaitTicks(filter, 1);
    TEST_ASSERT_TRUE(IsSwitchedOn(filter));
    WaitTicks(filter, 98);
    TEST_ASSERT_TRUE(IsSwitchedOn(filter));
    WaitTicks(filter, 1);
    TEST_ASSERT_FALSE(IsSwitchedOn(filter));
}

void SwitchFilter_State_RunningTimer_WithFeedback_FollowsTheModule()
{
    // Arrange
    MockFilterStateStore store;
    store.States["hall"] = "[State]\nOnTimer=Running\n";
    SwitchFilter filter("hall", &store);
    TEST_ASSERT_TRUE(filter.TryApplySettings("OnDuration:10"));
    auto modulePin = PinFactory::CreateOutputPin<DigitalValue>();
    Pin::Connect(filter.GetFeedbackInputPin(), modulePin);

    // Act & Assert: not known yet whether it is on
    WaitTicks(filter, 5);
    TEST_ASSERT_FALSE(IsSwitchedOn(filter));

    // Act & Assert: the module answers that it is still on
    modulePin->SetState(DigitalValue(true));
    TEST_ASSERT_TRUE(IsSwitchedOn(filter));
    WaitTicks(filter, 95);
    TEST_ASSERT_FALSE(IsSwitchedOn(filter));
}

void SwitchFilter_State_RunningTimer_SwitchedByHandFirst_DoesNotResume()
{
    // Arrange
    MockFilterStateStore store;
    store.States["hall"] = "[State]\nOnTimer=Running\n";
    SwitchFilter filter("hall", &store);
    TEST_ASSERT_TRUE(filter.TryApplySettings("OnDuration:10"));

    // Act
    filter.SetState(DigitalValue(true));
    WaitTicks(filter, 500);

    // Assert
    TEST_ASSERT_TRUE(IsSwitchedOn(filter));
}

void SwitchFilter_State_RunningTimer_DurationRemoved_StaysOff()
{
    // Arrange
    MockFilterStateStore store;
    store.States["hall"] = "[State]\nOnTimer=Running\n";
    SwitchFilter filter("hall", &store);

    // Act
    WaitTicks(filter, 100);

    // Assert
    TEST_ASSERT_FALSE(IsSwitchedOn(filter));
    TEST_ASSERT_EQUAL_STRING("[State]\nOnTimer=Stopped\n", store.States["hall"].c_str());
}

int main()
{
    UNITY_BEGIN();
    
    RUN_TEST(SwitchFilter_Constructor_CreatesPins);
    RUN_TEST(SwitchFilter_ToggleInput_ChangesControlOutput);
    RUN_TEST(SwitchFilter_FeedbackInput_ForwardsToFeedbackOutput);
    RUN_TEST(SwitchFilter_OnInput_SwitchesOnAndStaysOn);
    RUN_TEST(SwitchFilter_OffInput_SwitchesOffAndStaysOff);
    RUN_TEST(SwitchFilter_OnAndOffInputsHeld_LastPulseWins);
    RUN_TEST(SwitchFilter_OnAndOffInputs_FeedbackConnected_WaitForFeedback);
    RUN_TEST(SwitchFilter_Timer_SwitchesOffAfterOnDuration);
    RUN_TEST(SwitchFilter_Timer_DefaultSettings_StaysOn);
    RUN_TEST(SwitchFilter_Timer_NextPulse_RestartsTime);
    RUN_TEST(SwitchFilter_Timer_OnInputHeld_TimeStartsOnRelease);
    RUN_TEST(SwitchFilter_Timer_SwitchedOnByHand_IgnoresOnInput);
    RUN_TEST(SwitchFilter_Timer_SetStateOnWhileRunning_StaysOn);
    RUN_TEST(SwitchFilter_Timer_SwitchedOffWhileRunning_StopsTimer);
    RUN_TEST(SwitchFilter_Timer_FeedbackConnected_SwitchesOffAndStopsWithFeedback);

    RUN_TEST(SwitchFilter_GetPin_ReturnsPinByDirectionAndIndex);
    RUN_TEST(SwitchFilter_GetPin_OutOfRange_ReturnsEmpty);

    RUN_TEST(SwitchFilter_State_IsSavedWhenTheTimerStartsAndStops);
    RUN_TEST(SwitchFilter_State_IsNotSavedWithoutATimer);
    RUN_TEST(SwitchFilter_State_RunningTimer_NoFeedback_SwitchesOnAndOffAgain);
    RUN_TEST(SwitchFilter_State_RunningTimer_WithFeedback_FollowsTheModule);
    RUN_TEST(SwitchFilter_State_RunningTimer_SwitchedByHandFirst_DoesNotResume);
    RUN_TEST(SwitchFilter_State_RunningTimer_DurationRemoved_StaysOff);
    
    return UNITY_END();
}
