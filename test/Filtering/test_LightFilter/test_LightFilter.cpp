#include <unity.h>
#include <algorithm>
#include <memory>

#include <Filters/LightFilter.h>
#include <Modules/RelaisModule.h>
#include <PinFactory.h>
#include "../../Mocks/MockFilterStateStore.h"
#include "../../Mocks/MockBus.h"
#include "../../Mocks/MockLocalClock.h"

namespace
{
    struct TimedLight
    {
        MockLocalClock clock;
        LightFilter filter { {}, nullptr, &clock };
        std::shared_ptr<Pin> toggle = filter.GetToggleInputPin().lock();
        std::shared_ptr<Pin> on = filter.GetOnInputPin().lock();
        std::shared_ptr<Pin> off = filter.GetOffInputPin().lock();

        explicit TimedLight(std::string_view settings = "OnDuration:10") { TEST_ASSERT_TRUE(filter.TryApplySettings(settings)); }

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

void LightFilter_Constructor_CreatesPins()
{
    // Arrange
    LightFilter filter;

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

void LightFilter_ToggleInput_ChangesControlOutput()
{
    // Arrange
    LightFilter filter;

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

void LightFilter_FeedbackInput_ForwardsToFeedbackOutput()
{
    // Arrange
    LightFilter filter;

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

void LightFilter_OnInput_SwitchesOnAndStaysOn()
{
    // Arrange
    LightFilter filter;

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

void LightFilter_OffInput_SwitchesOffAndStaysOff()
{
    // Arrange
    LightFilter filter;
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

void LightFilter_OnAndOffInputsHeld_LastPulseWins()
{
    // Arrange
    LightFilter filter;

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

void LightFilter_OnAndOffInputs_FeedbackConnected_WaitForFeedback()
{
    // Arrange
    LightFilter filter;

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

void LightFilter_Timer_SwitchesOffAfterOnDuration()
{
    // Arrange
    TimedLight light;

    // Act & Assert
    light.Pulse(light.on);
    light.Wait(99);
    TEST_ASSERT_TRUE(light.IsOn());

    light.Wait(1);
    TEST_ASSERT_FALSE(light.IsOn());
    TEST_ASSERT_EQUAL(DigitalValue(false), light.filter.GetFeedbackOutputPin().lock()->GetStateAs<DigitalValue>());
}

void LightFilter_Timer_DefaultSettings_StaysOn()
{
    // Arrange
    TimedLight light("");

    // Act & Assert
    light.Pulse(light.on);
    light.Wait(100000);
    TEST_ASSERT_TRUE(light.IsOn());
}

void LightFilter_Timer_NextPulse_RestartsTime()
{
    // Arrange
    TimedLight light;

    // Act & Assert
    light.Pulse(light.on);
    light.Wait(60);
    light.Pulse(light.on);
    light.Wait(99);
    TEST_ASSERT_TRUE(light.IsOn());

    light.Wait(1);
    TEST_ASSERT_FALSE(light.IsOn());
}

void LightFilter_Timer_OnInputHeld_TimeStartsOnRelease()
{
    // Arrange
    TimedLight light;

    // Act & Assert
    light.on->SetState(DigitalValue(true));
    light.Wait(500);
    TEST_ASSERT_TRUE(light.IsOn());

    light.on->SetState(DigitalValue(false));
    light.Wait(99);
    TEST_ASSERT_TRUE(light.IsOn());

    light.Wait(1);
    TEST_ASSERT_FALSE(light.IsOn());
}

void LightFilter_OnInputSchedule_LimitsTheOnInput()
{
    // Arrange
    TimedLight light;
    TEST_ASSERT_TRUE(light.filter.TrySetSchedule("1234567 22:00 Enabled,1234567 06:30 Disabled"));

    // Act & Assert
    const auto switchesOnAt = [&](int hours, int minutes)
    {
        light.clock.Set(2, hours, minutes);
        light.Pulse(light.on);
        const bool isOn = light.IsOn();
        light.Pulse(light.off);
        return isOn;
    };
    TEST_ASSERT_FALSE(switchesOnAt(21, 59));
    TEST_ASSERT_TRUE(switchesOnAt(22, 0));
    TEST_ASSERT_TRUE(switchesOnAt(6, 29));
    TEST_ASSERT_FALSE(switchesOnAt(6, 30));
}

void LightFilter_OnInputSchedule_TimeNotKnown_OnInputWorks()
{
    // Arrange
    TimedLight light;
    TEST_ASSERT_TRUE(light.filter.TrySetSchedule("1234567 00:00 Disabled"));

    // Act
    light.Pulse(light.on);

    // Assert
    TEST_ASSERT_TRUE(light.IsOn());
}

void LightFilter_OnInputSchedule_Disabled_OtherInputsWork()
{
    // Arrange
    TimedLight light;
    TEST_ASSERT_TRUE(light.filter.TrySetSchedule("1234567 00:00 Disabled"));
    light.clock.Set(0, 12, 0);

    // Act & Assert
    light.Pulse(light.toggle);
    TEST_ASSERT_TRUE(light.IsOn());

    light.Pulse(light.off);
    TEST_ASSERT_FALSE(light.IsOn());

    light.filter.SetState(DigitalValue(true));
    TEST_ASSERT_TRUE(light.IsOn());
}

void LightFilter_OnInputSchedule_DisabledWhileHeld_FinishesTheTimer()
{
    // Arrange
    TimedLight light;
    TEST_ASSERT_TRUE(light.filter.TrySetSchedule("1234567 06:30 Enabled,1234567 22:00 Disabled"));
    light.clock.Set(0, 21, 59);
    light.on->SetState(DigitalValue(true));
    light.Wait(500);
    TEST_ASSERT_TRUE(light.IsOn());

    // Act & Assert
    light.clock.Set(0, 22, 0);
    light.Wait(50);
    light.Pulse(light.on);
    light.Wait(49);
    TEST_ASSERT_TRUE(light.IsOn());

    light.Wait(1);
    TEST_ASSERT_FALSE(light.IsOn());
}

void LightFilter_Timer_SwitchedOnByHand_IgnoresOnInput()
{
    // Arrange
    TimedLight light;

    // Act & Assert
    light.Pulse(light.toggle);
    light.Pulse(light.on);
    light.Wait(500);
    TEST_ASSERT_TRUE(light.IsOn());
}

void LightFilter_Timer_SetStateOnWhileRunning_StaysOn()
{
    // Arrange
    TimedLight light;

    // Act & Assert
    light.Pulse(light.on);
    light.filter.SetState(DigitalValue(true));
    light.Wait(500);
    TEST_ASSERT_TRUE(light.IsOn());
}

void LightFilter_Timer_SwitchedOffWhileRunning_StopsTimer()
{
    // Arrange
    TimedLight light;

    // Act & Assert
    // Without stopping, the old timer would switch off what is switched on by hand afterwards
    for (const auto& pin : { light.off, light.toggle })
    {
        light.Pulse(light.on);
        light.Wait(50);
        light.Pulse(pin);
        TEST_ASSERT_FALSE(light.IsOn());

        light.Pulse(light.toggle);
        light.Wait(500);
        TEST_ASSERT_TRUE(light.IsOn());

        light.Pulse(light.off);
    }
}

void LightFilter_Timer_FeedbackConnected_SwitchesOffAndStopsWithFeedback()
{
    // Arrange
    TimedLight light;

    // Act & Assert
    auto feedback = PinFactory::CreateOutputPin<DigitalValue>();
    Pin::Connect(light.filter.GetFeedbackInputPin(), feedback);

    // The feedback of the module does not stop the timer
    light.Pulse(light.on);
    feedback->SetState(DigitalValue(true));
    light.Wait(100);
    TEST_ASSERT_FALSE(light.IsOn());
    feedback->SetState(DigitalValue(false));

    // Switched off and on again at the module itself: the old timer no longer runs
    light.Pulse(light.on);
    feedback->SetState(DigitalValue(true));
    light.Wait(50);
    feedback->SetState(DigitalValue(false));
    feedback->SetState(DigitalValue(true));
    light.Wait(500);
    TEST_ASSERT_TRUE(light.IsOn());
}

static void WaitTicks(LightFilter& filter, int ticks)
{
    for (auto i = 0; i < ticks; i++)
        filter.Every100Ms();
}

static void PulseOn(LightFilter& filter)
{
    auto onPin = filter.GetOnInputPin().lock();
    onPin->SetState(DigitalValue(true));
    onPin->SetState(DigitalValue(false));
}

static bool IsSwitchedOn(const LightFilter& filter)
{
    return filter.GetControlOutputPin().lock()->GetStateAs<DigitalValue>();
}

void LightFilter_State_IsSavedWhenTheTimerStartsAndStops()
{
    // Arrange
    MockFilterStateStore store;
    LightFilter filter("hall", &store);
    TEST_ASSERT_TRUE(filter.TryApplySettings("OnDuration:60"));

    // Act & Assert: not at once
    PulseOn(filter);
    WaitTicks(filter, LightFilter::SaveDelayIn100Ms - 1);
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

void LightFilter_State_IsNotSavedWithoutATimer()
{
    // Arrange
    MockFilterStateStore store;
    LightFilter filter("hall", &store);

    // Act
    PulseOn(filter);
    WaitTicks(filter, 100);
    filter.SetState(DigitalValue(false));
    WaitTicks(filter, 100);

    // Assert
    TEST_ASSERT_EQUAL(0, store.Saves);
}

void LightFilter_State_RunningTimer_NoFeedback_SwitchesOnAndOffAgain()
{
    // Arrange
    MockFilterStateStore store;
    store.States["hall"] = "[State]\nOnTimer=Running\n";
    LightFilter filter("hall", &store);
    TEST_ASSERT_TRUE(filter.TryApplySettings("OnDuration:10"));

    // Act & Assert
    WaitTicks(filter, 1);
    TEST_ASSERT_TRUE(IsSwitchedOn(filter));
    WaitTicks(filter, 98);
    TEST_ASSERT_TRUE(IsSwitchedOn(filter));
    WaitTicks(filter, 1);
    TEST_ASSERT_FALSE(IsSwitchedOn(filter));
}

void LightFilter_State_RunningTimer_WithFeedback_FollowsTheModule()
{
    // Arrange
    MockFilterStateStore store;
    store.States["hall"] = "[State]\nOnTimer=Running\n";
    LightFilter filter("hall", &store);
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

void LightFilter_State_RunningTimer_SwitchedByHandFirst_DoesNotResume()
{
    // Arrange
    MockFilterStateStore store;
    store.States["hall"] = "[State]\nOnTimer=Running\n";
    LightFilter filter("hall", &store);
    TEST_ASSERT_TRUE(filter.TryApplySettings("OnDuration:10"));

    // Act
    filter.SetState(DigitalValue(true));
    WaitTicks(filter, 500);

    // Assert
    TEST_ASSERT_TRUE(IsSwitchedOn(filter));
}

void LightFilter_State_RunningTimer_DurationRemoved_StaysOff()
{
    // Arrange
    MockFilterStateStore store;
    store.States["hall"] = "[State]\nOnTimer=Running\n";
    LightFilter filter("hall", &store);

    // Act
    WaitTicks(filter, 100);

    // Assert
    TEST_ASSERT_FALSE(IsSwitchedOn(filter));
    TEST_ASSERT_EQUAL_STRING("[State]\nOnTimer=Stopped\n", store.States["hall"].c_str());
}

// The relay keeps its state while the controller restarts
void LightFilter_Restart_WithFeedback_StaysOn()
{
    // Arrange
    MockBus bus;
    bus.SucceedsWhenQueueIsEmpty = true;
    RelaisModule module(bus, 0x10, 8);
    LightFilter filter;
    TEST_ASSERT_TRUE(Pin::Connect(module.GetPin(PinDirection::Input, 0), filter.GetControlOutputPin()));
    TEST_ASSERT_TRUE(Pin::Connect(filter.GetFeedbackInputPin(), module.GetPin(PinDirection::Output, 0)));
    bus.QueueResponse({ .Success = true, .RespondedWithTypeAndData = true, .Data = 0x0001 }); // Relay 0 is on

    // Act
    for (auto i = 0; i < 5; i++)
        module.Tick(0);

    // Assert
    TEST_ASSERT_TRUE(filter.GetFeedbackOutputPin().lock()->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(0, std::count(bus.SentData.begin(), bus.SentData.end(), 0x02));
}

void LightFilter_Restart_WithoutFeedback_SwitchesOff()
{
    // Arrange
    MockBus bus;
    bus.SucceedsWhenQueueIsEmpty = true;
    RelaisModule module(bus, 0x10, 8);
    LightFilter filter;
    TEST_ASSERT_TRUE(Pin::Connect(module.GetPin(PinDirection::Input, 0), filter.GetControlOutputPin()));
    bus.QueueResponse({ .Success = true, .RespondedWithTypeAndData = true, .Data = 0x0001 }); // Relay 0 is on

    // Act
    for (auto i = 0; i < 5; i++)
        module.Tick(0);

    // Assert: The filter counts as off, so the relay must be too
    TEST_ASSERT_FALSE(filter.GetFeedbackOutputPin().lock()->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(1, std::count(bus.SentData.begin(), bus.SentData.end(), 0x02));
}

int main()
{
    UNITY_BEGIN();
    
    RUN_TEST(LightFilter_Constructor_CreatesPins);
    RUN_TEST(LightFilter_ToggleInput_ChangesControlOutput);
    RUN_TEST(LightFilter_FeedbackInput_ForwardsToFeedbackOutput);
    RUN_TEST(LightFilter_OnInput_SwitchesOnAndStaysOn);
    RUN_TEST(LightFilter_OffInput_SwitchesOffAndStaysOff);
    RUN_TEST(LightFilter_OnAndOffInputsHeld_LastPulseWins);
    RUN_TEST(LightFilter_OnAndOffInputs_FeedbackConnected_WaitForFeedback);
    RUN_TEST(LightFilter_Timer_SwitchesOffAfterOnDuration);
    RUN_TEST(LightFilter_Timer_DefaultSettings_StaysOn);
    RUN_TEST(LightFilter_Timer_NextPulse_RestartsTime);
    RUN_TEST(LightFilter_Timer_OnInputHeld_TimeStartsOnRelease);
    RUN_TEST(LightFilter_OnInputSchedule_LimitsTheOnInput);
    RUN_TEST(LightFilter_OnInputSchedule_TimeNotKnown_OnInputWorks);
    RUN_TEST(LightFilter_OnInputSchedule_Disabled_OtherInputsWork);
    RUN_TEST(LightFilter_OnInputSchedule_DisabledWhileHeld_FinishesTheTimer);
    RUN_TEST(LightFilter_Timer_SwitchedOnByHand_IgnoresOnInput);
    RUN_TEST(LightFilter_Timer_SetStateOnWhileRunning_StaysOn);
    RUN_TEST(LightFilter_Timer_SwitchedOffWhileRunning_StopsTimer);
    RUN_TEST(LightFilter_Timer_FeedbackConnected_SwitchesOffAndStopsWithFeedback);

    RUN_TEST(LightFilter_State_IsSavedWhenTheTimerStartsAndStops);
    RUN_TEST(LightFilter_State_IsNotSavedWithoutATimer);
    RUN_TEST(LightFilter_State_RunningTimer_NoFeedback_SwitchesOnAndOffAgain);
    RUN_TEST(LightFilter_State_RunningTimer_WithFeedback_FollowsTheModule);
    RUN_TEST(LightFilter_State_RunningTimer_SwitchedByHandFirst_DoesNotResume);
    RUN_TEST(LightFilter_State_RunningTimer_DurationRemoved_StaysOff);
    RUN_TEST(LightFilter_Restart_WithFeedback_StaysOn);
    RUN_TEST(LightFilter_Restart_WithoutFeedback_SwitchesOff);

    return UNITY_END();
}
