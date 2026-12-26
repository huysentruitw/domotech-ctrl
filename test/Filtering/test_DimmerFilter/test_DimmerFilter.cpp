#include <unity.h>
#include <memory>
#include <string>
#include <vector>

#include <Filters/DimmerFilter.h>
#include <Modules/DimmerModule.h>
#include "../../Mocks/MockBus.h"
#include "../../Mocks/MockFilterStateStore.h"

void setUp(void)
{
    // Setup for each test
}

void tearDown(void)
{
    // Cleanup after each test
}

void DimmerFilter_Constructor_CreatesPins()
{
    // Arrange
    DimmerFilter filter;

    // Act
    // Assert
    TEST_ASSERT_EQUAL(3, filter.GetPinCount(PinDirection::Input));
    TEST_ASSERT_EQUAL(2, filter.GetPinCount(PinDirection::Output));

    auto togglePin = filter.GetPin(PinDirection::Input, 0).lock();
    auto controlPin = filter.GetPin(PinDirection::Output, 0).lock();
    auto feedbackPin = filter.GetPin(PinDirection::Output, 1).lock();

    TEST_ASSERT_NOT_NULL(togglePin.get());
    TEST_ASSERT_TRUE(filter.GetPin(PinDirection::Input, 1).lock() == filter.GetOnInputPin().lock());
    TEST_ASSERT_TRUE(filter.GetPin(PinDirection::Input, 2).lock() == filter.GetOffInputPin().lock());
    TEST_ASSERT_NOT_NULL(controlPin.get());
    TEST_ASSERT_NOT_NULL(feedbackPin.get());

    TEST_ASSERT_EQUAL(DigitalValue(false), togglePin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DimmerControlValue(0, 2), controlPin->GetStateAs<DimmerControlValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackPin->GetStateAs<DigitalValue>());
}

void DimmerFilter_ToggleInput_ChangesControlOutput()
{
    // Arrange
    DimmerFilter filter;

    auto togglePin = filter.GetPin(PinDirection::Input, 0).lock();
    auto controlPin = filter.GetPin(PinDirection::Output, 0).lock();
    auto feedbackPin = filter.GetPin(PinDirection::Output, 1).lock();

    // Act: Short press (true then false quickly, simulating < 300ms press)
    togglePin->SetState(DigitalValue(true));
    togglePin->SetState(DigitalValue(false));

    // Assert: After short press release, should toggle to 100% with 2 seconds fade time
    TEST_ASSERT_EQUAL(DimmerControlValue(100, 2), controlPin->GetStateAs<DimmerControlValue>());
    TEST_ASSERT_EQUAL(DigitalValue(true), feedbackPin->GetStateAs<DigitalValue>());

    // Act: Another short press
    togglePin->SetState(DigitalValue(true));
    togglePin->SetState(DigitalValue(false));

    // Assert: Should toggle back to 0% with 2 seconds fade time
    TEST_ASSERT_EQUAL(DimmerControlValue(0, 2), controlPin->GetStateAs<DimmerControlValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackPin->GetStateAs<DigitalValue>());
}

void DimmerFilter_LongPress_DimmsUpward()
{
    // Arrange
    DimmerFilter filter;

    auto togglePin = filter.GetPin(PinDirection::Input, 0).lock();
    auto controlPin = filter.GetPin(PinDirection::Output, 0).lock();

    // Start dimmer at 50%
    filter.SetState(DimmerControlValue(50, 0));
    TEST_ASSERT_EQUAL(50, controlPin->GetStateAs<DimmerControlValue>().GetPercentage());

    // Act: Long press - button press
    togglePin->SetState(DigitalValue(true));

    // Simulate button held - call Every100Ms through Filter interface to increment press duration
    // First call: duration = 1 (100ms)
    static_cast<Filter&>(filter).Every100Ms();
    TEST_ASSERT_EQUAL(50, controlPin->GetStateAs<DimmerControlValue>().GetPercentage());

    // Second call: duration = 2 (200ms)
    static_cast<Filter&>(filter).Every100Ms();
    TEST_ASSERT_EQUAL(50, controlPin->GetStateAs<DimmerControlValue>().GetPercentage());

    // Third call: duration = 3 (300ms) - should start dimming
    static_cast<Filter&>(filter).Every100Ms();
    TEST_ASSERT_EQUAL(52, controlPin->GetStateAs<DimmerControlValue>().GetPercentage());

    // Continue dimming up while button is held
    static_cast<Filter&>(filter).Every100Ms();
    TEST_ASSERT_EQUAL(54, controlPin->GetStateAs<DimmerControlValue>().GetPercentage());

    static_cast<Filter&>(filter).Every100Ms();
    TEST_ASSERT_EQUAL(56, controlPin->GetStateAs<DimmerControlValue>().GetPercentage());

    // Act: Button released after long press
    togglePin->SetState(DigitalValue(false));

    // Assert: Brightness should remain at 56%, dimming should stop
    TEST_ASSERT_EQUAL(56, controlPin->GetStateAs<DimmerControlValue>().GetPercentage());

    // Verify no further dimming after release
    static_cast<Filter&>(filter).Every100Ms();
    TEST_ASSERT_EQUAL(56, controlPin->GetStateAs<DimmerControlValue>().GetPercentage());
}

static void PressButton(DimmerFilter& filter, int durationInHundredMs)
{
    auto togglePin = filter.GetToggleInputPin().lock();

    togglePin->SetState(DigitalValue(true));
    for (int i = 0; i < durationInHundredMs; i++)
        static_cast<Filter&>(filter).Every100Ms();
    togglePin->SetState(DigitalValue(false));
}

static int GetPercentage(const DimmerFilter& filter)
{
    return filter.GetControlOutputPin().lock()->GetStateAs<DimmerControlValue>().GetPercentage();
}

static bool IsFeedbackOn(const DimmerFilter& filter)
{
    return filter.GetFeedbackOutputPin().lock()->GetStateAs<DigitalValue>() == DigitalValue(true);
}

void DimmerFilter_SecondLongPress_DimsDownward()
{
    DimmerFilter filter;
    filter.SetState(DimmerControlValue(50, 0));

    PressButton(filter, 5);
    TEST_ASSERT_EQUAL(56, GetPercentage(filter));

    PressButton(filter, 5);
    TEST_ASSERT_EQUAL(50, GetPercentage(filter));
}

void DimmerFilter_ThirdLongPress_DimsUpwardAgain()
{
    DimmerFilter filter;
    filter.SetState(DimmerControlValue(50, 0));

    PressButton(filter, 5);
    PressButton(filter, 5);
    PressButton(filter, 5);

    TEST_ASSERT_EQUAL(56, GetPercentage(filter));
}

void DimmerFilter_ShortPressesBetweenLongPresses_KeepDimmingDirectionAlternating()
{
    DimmerFilter filter;
    filter.SetState(DimmerControlValue(50, 0));

    PressButton(filter, 5);
    PressButton(filter, 1);
    PressButton(filter, 1);
    PressButton(filter, 5);

    TEST_ASSERT_EQUAL(50, GetPercentage(filter));
}

void DimmerFilter_LongPressWhenOff_TurnsOnAndDimsUpward()
{
    DimmerFilter filter;

    PressButton(filter, 5);

    TEST_ASSERT_EQUAL(6, GetPercentage(filter));
    TEST_ASSERT_TRUE(IsFeedbackOn(filter));
}

void DimmerFilter_LongPressAtMaximum_DimsDownward()
{
    DimmerFilter filter;
    filter.SetState(DimmerControlValue(100, 0));

    PressButton(filter, 5);

    TEST_ASSERT_EQUAL(94, GetPercentage(filter));
}

void DimmerFilter_LongPressAtMinimum_DimsUpward()
{
    DimmerFilter filter;
    filter.SetState(DimmerControlValue(DimmerFilter::MinimumDimPercentage, 0));

    PressButton(filter, 5);

    TEST_ASSERT_EQUAL(DimmerFilter::MinimumDimPercentage + 3 * DimmerFilter::DimStepPercentage, GetPercentage(filter));
}

void DimmerFilter_DimmingUpward_StopsAtMaximum()
{
    DimmerFilter filter;
    filter.SetState(DimmerControlValue(98, 0));

    PressButton(filter, 10);

    TEST_ASSERT_EQUAL(100, GetPercentage(filter));
}

void DimmerFilter_DimmingDownward_StopsAtMinimumAndStaysOn()
{
    DimmerFilter filter;
    filter.SetState(DimmerControlValue(100, 0));

    PressButton(filter, 150);

    TEST_ASSERT_EQUAL(DimmerFilter::MinimumDimPercentage, GetPercentage(filter));
    TEST_ASSERT_TRUE(IsFeedbackOn(filter));
}

void DimmerFilter_ShortPressAfterDimming_RestoresDimmedPercentage()
{
    DimmerFilter filter;
    filter.SetState(DimmerControlValue(50, 0));

    PressButton(filter, 5);
    PressButton(filter, 1);
    TEST_ASSERT_EQUAL(0, GetPercentage(filter));

    PressButton(filter, 1);
    TEST_ASSERT_EQUAL(56, GetPercentage(filter));
}

static void Pulse(const std::weak_ptr<Pin>& pin)
{
    pin.lock()->SetState(DigitalValue(true));
    pin.lock()->SetState(DigitalValue(false));
}

static void Wait(DimmerFilter& filter, int hundredsOfMs)
{
    for (int i = 0; i < hundredsOfMs; i++)
        static_cast<Filter&>(filter).Every100Ms();
}

void DimmerFilter_OnInput_SwitchesOnAtLastPercentage()
{
    DimmerFilter filter;
    filter.SetState(DimmerControlValue(40, 0));
    filter.SetState(DimmerControlValue(0, 0));

    Pulse(filter.GetOnInputPin());

    TEST_ASSERT_EQUAL(DimmerControlValue(40, 2), filter.GetControlOutputPin().lock()->GetStateAs<DimmerControlValue>());
    TEST_ASSERT_TRUE(IsFeedbackOn(filter));
}

void DimmerFilter_OnInput_AlreadyOn_KeepsPercentage()
{
    DimmerFilter filter;
    TEST_ASSERT_TRUE(filter.TryApplySettings("OnLevel:20"));
    filter.SetState(DimmerControlValue(70, 0));

    Pulse(filter.GetOnInputPin());

    TEST_ASSERT_EQUAL(70, GetPercentage(filter));
}

void DimmerFilter_OffInput_SwitchesOffAndStaysOff()
{
    DimmerFilter filter;
    filter.SetState(DimmerControlValue(70, 0));

    Pulse(filter.GetOffInputPin());
    TEST_ASSERT_EQUAL(DimmerControlValue(0, 2), filter.GetControlOutputPin().lock()->GetStateAs<DimmerControlValue>());
    TEST_ASSERT_FALSE(IsFeedbackOn(filter));

    Pulse(filter.GetOffInputPin());
    TEST_ASSERT_EQUAL(0, GetPercentage(filter));
}

void DimmerFilter_OnLevel_IsUsedByOnInputOnly()
{
    DimmerFilter filter;
    TEST_ASSERT_TRUE(filter.TryApplySettings("OnLevel:20"));
    filter.SetState(DimmerControlValue(80, 0));
    Pulse(filter.GetOffInputPin());

    Pulse(filter.GetOnInputPin());
    TEST_ASSERT_EQUAL(20, GetPercentage(filter));
    TEST_ASSERT_EQUAL(80, filter.GetLastOnPercentage());

    // The button returns to the brightness that was set by hand
    PressButton(filter, 1);
    TEST_ASSERT_EQUAL(0, GetPercentage(filter));
    PressButton(filter, 1);
    TEST_ASSERT_EQUAL(80, GetPercentage(filter));
}

void DimmerFilter_OnLevel_OutOfRange_IsRejected()
{
    DimmerFilter filter;

    TEST_ASSERT_TRUE(filter.TryApplySettings("OnLevel:100"));
    TEST_ASSERT_FALSE(filter.TryApplySettings("OnLevel:101"));
    TEST_ASSERT_FALSE(filter.TryApplySettings("OnLevel:-1"));
}

void DimmerFilter_Timer_SwitchesOffAfterOnDuration()
{
    DimmerFilter filter;
    TEST_ASSERT_TRUE(filter.TryApplySettings("OnDuration:10,OnLevel:20"));

    Pulse(filter.GetOnInputPin());
    Wait(filter, 99);
    TEST_ASSERT_EQUAL(20, GetPercentage(filter));

    Wait(filter, 1);
    TEST_ASSERT_EQUAL(DimmerControlValue(0, 2), filter.GetControlOutputPin().lock()->GetStateAs<DimmerControlValue>());
    TEST_ASSERT_FALSE(IsFeedbackOn(filter));
}

void DimmerFilter_Timer_DefaultSettings_StaysOn()
{
    DimmerFilter filter;

    Pulse(filter.GetOnInputPin());
    Wait(filter, 100000);

    TEST_ASSERT_EQUAL(100, GetPercentage(filter));
}

void DimmerFilter_Timer_NextPulse_RestartsTime()
{
    DimmerFilter filter;
    TEST_ASSERT_TRUE(filter.TryApplySettings("OnDuration:10,OnLevel:20"));

    Pulse(filter.GetOnInputPin());
    Wait(filter, 60);
    Pulse(filter.GetOnInputPin());
    Wait(filter, 99);
    TEST_ASSERT_EQUAL(20, GetPercentage(filter));

    Wait(filter, 1);
    TEST_ASSERT_EQUAL(0, GetPercentage(filter));
}

void DimmerFilter_Timer_OnInputHeld_TimeStartsOnRelease()
{
    DimmerFilter filter;
    TEST_ASSERT_TRUE(filter.TryApplySettings("OnDuration:10"));
    const auto onPin = filter.GetOnInputPin().lock();

    onPin->SetState(DigitalValue(true));
    Wait(filter, 500);
    TEST_ASSERT_EQUAL(100, GetPercentage(filter));

    onPin->SetState(DigitalValue(false));
    Wait(filter, 99);
    TEST_ASSERT_EQUAL(100, GetPercentage(filter));

    Wait(filter, 1);
    TEST_ASSERT_EQUAL(0, GetPercentage(filter));
}

void DimmerFilter_Timer_SwitchedOnByHand_IgnoresOnInput()
{
    DimmerFilter filter;
    TEST_ASSERT_TRUE(filter.TryApplySettings("OnDuration:10,OnLevel:20"));

    PressButton(filter, 1);
    Pulse(filter.GetOnInputPin());
    Wait(filter, 500);

    TEST_ASSERT_EQUAL(100, GetPercentage(filter));
}

void DimmerFilter_Timer_DimmedByHandWhileRunning_StaysOn()
{
    for (const char* settings : { "OnDuration:10,OnLevel:20", "OnDuration:10,OnLevel:100" })
    {
        DimmerFilter filter;
        TEST_ASSERT_TRUE(filter.TryApplySettings(settings));

        Pulse(filter.GetOnInputPin());
        PressButton(filter, 5);
        const int dimmedTo = GetPercentage(filter);
        Wait(filter, 500);

        TEST_ASSERT_GREATER_THAN(0, dimmedTo);
        TEST_ASSERT_EQUAL(dimmedTo, GetPercentage(filter));
    }
}

void DimmerFilter_Timer_SetStateWhileRunning_StaysOn()
{
    DimmerFilter filter;
    TEST_ASSERT_TRUE(filter.TryApplySettings("OnDuration:10,OnLevel:20"));

    Pulse(filter.GetOnInputPin());
    filter.SetState(DimmerControlValue(60, 1));
    Wait(filter, 500);

    TEST_ASSERT_EQUAL(60, GetPercentage(filter));
}

void DimmerFilter_Timer_SwitchedOffWhileRunning_StopsTimer()
{
    DimmerFilter filter;
    TEST_ASSERT_TRUE(filter.TryApplySettings("OnDuration:10,OnLevel:20"));

    Pulse(filter.GetOnInputPin());
    Wait(filter, 50);
    Pulse(filter.GetOffInputPin());
    TEST_ASSERT_EQUAL(0, GetPercentage(filter));

    // Without stopping, the old timer would switch off what is switched on by hand afterwards
    PressButton(filter, 1);
    Wait(filter, 500);
    TEST_ASSERT_EQUAL(100, GetPercentage(filter));
}

static void WaitTicks(DimmerFilter& filter, int ticks)
{
    for (auto i = 0; i < ticks; i++)
        static_cast<Filter&>(filter).Every100Ms();
}

static int LevelOf(const DimmerFilter& filter)
{
    return filter.GetControlOutputPin().lock()->GetStateAs<DimmerControlValue>().GetPercentage();
}

void DimmerFilter_State_LongPress_IsSavedOnceAfterwards()
{
    // Arrange
    MockFilterStateStore store;
    DimmerFilter filter("living", &store);
    filter.SetState(DimmerControlValue(100));
    auto togglePin = filter.GetToggleInputPin().lock();

    // Act: dim for 2 seconds
    togglePin->SetState(DigitalValue(true));
    WaitTicks(filter, 20);
    togglePin->SetState(DigitalValue(false));

    // Assert
    const int level = LevelOf(filter);
    TEST_ASSERT_LESS_THAN(100, level);
    TEST_ASSERT_EQUAL(0, store.Saves);
    WaitTicks(filter, 500);
    TEST_ASSERT_EQUAL(1, store.Saves);
    TEST_ASSERT_EQUAL_STRING(("[State]\nLevel=" + std::to_string(level) + "\nOnTimer=Stopped\nCurrent=" + std::to_string(level) + "\n").c_str(), store.States["living"].c_str());
}

void DimmerFilter_State_ManyChanges_AreSavedOnce()
{
    // Arrange
    MockFilterStateStore store;
    DimmerFilter filter("living", &store);

    // Act: like someone dragging the slider in Home Assistant, for longer than the delay
    for (auto level = 1; level <= 90; level++)
    {
        filter.SetState(DimmerControlValue(level));
        WaitTicks(filter, 2);
    }

    // Assert
    TEST_ASSERT_EQUAL(0, store.Saves);
    WaitTicks(filter, 500);
    TEST_ASSERT_EQUAL(1, store.Saves);
    TEST_ASSERT_EQUAL_STRING("[State]\nLevel=90\nOnTimer=Stopped\nCurrent=90\n", store.States["living"].c_str());
}

void DimmerFilter_State_SwitchingOffAndOn_IsSavedOnceAfterwards()
{
    // Arrange
    MockFilterStateStore store;
    store.States["living"] = "[State]\nLevel=40\nOnTimer=Stopped\nCurrent=0\n";
    DimmerFilter filter("living", &store);

    // Act
    for (auto i = 0; i < 5; i++)
    {
        auto togglePin = filter.GetToggleInputPin().lock();
        togglePin->SetState(DigitalValue(true));
        togglePin->SetState(DigitalValue(false));
        TEST_ASSERT_EQUAL(i % 2 == 0 ? 40 : 0, LevelOf(filter));
        WaitTicks(filter, 10);
    }

    // Assert
    TEST_ASSERT_EQUAL(0, store.Saves);
    WaitTicks(filter, 500);
    TEST_ASSERT_EQUAL(1, store.Saves);
    TEST_ASSERT_EQUAL_STRING("[State]\nLevel=40\nOnTimer=Stopped\nCurrent=40\n", store.States["living"].c_str());
}

void DimmerFilter_State_InvalidLevel_IsIgnored()
{
    for (const char* level : { "0", "101", "300", "-5", "abc", "50%", "" })
    {
        // Arrange
        MockFilterStateStore store;
        store.States["living"] = std::string("[State]\nLevel=") + level + "\n";

        // Act
        DimmerFilter filter("living", &store);

        // Assert
        TEST_ASSERT_EQUAL(100, filter.GetLastOnPercentage());
    }
}

void DimmerFilter_State_RunningTimer_SwitchesOnAndOffAgain()
{
    // Arrange
    MockFilterStateStore store;
    store.States["living"] = "[State]\nLevel=40\nOnTimer=Running\n";
    DimmerFilter filter("living", &store);
    TEST_ASSERT_TRUE(filter.TryApplySettings("OnDuration:10,OnLevel:25"));

    // Act & Assert
    WaitTicks(filter, 1);
    TEST_ASSERT_EQUAL(25, LevelOf(filter));
    WaitTicks(filter, 98);
    TEST_ASSERT_EQUAL(25, LevelOf(filter));
    WaitTicks(filter, 1);
    TEST_ASSERT_EQUAL(0, LevelOf(filter));
    TEST_ASSERT_EQUAL(40, filter.GetLastOnPercentage());
    WaitTicks(filter, 100);
    TEST_ASSERT_EQUAL_STRING("[State]\nLevel=40\nOnTimer=Stopped\nCurrent=0\n", store.States["living"].c_str());
}

void DimmerFilter_State_RunningTimer_SwitchedByHandFirst_DoesNotResume()
{
    // Arrange
    MockFilterStateStore store;
    store.States["living"] = "[State]\nLevel=40\nOnTimer=Running\n";
    DimmerFilter filter("living", &store);
    TEST_ASSERT_TRUE(filter.TryApplySettings("OnDuration:10"));

    // Act
    filter.SetState(DimmerControlValue(70));
    WaitTicks(filter, 500);

    // Assert
    TEST_ASSERT_EQUAL(70, LevelOf(filter));
}

// The module keeps its level while the controller restarts, so it must be told what the new filter thinks it is
struct DimmerAfterRestart
{
    MockBus Bus;
    DimmerModule Module { Bus, 0x10, 16 };
    DimmerFilter Filter;

    explicit DimmerAfterRestart(MockFilterStateStore* store = nullptr, bool powerLost = false)
        : Filter("living", store)
    {
        Bus.SucceedsWhenQueueIsEmpty = true;
        TEST_ASSERT_TRUE(Filter.TryApplySettings("OnDuration:10"));
        if (powerLost)
            static_cast<::Filter&>(Filter).OnPowerLost();
        TEST_ASSERT_TRUE(Pin::Connect(Module.GetPin(PinDirection::Input, 0), Filter.GetControlOutputPin()));
    }

    void Poll()
    {
        // Long enough for a module that is polled less often because it did not answer
        for (auto tick = 0; tick < 256; tick++)
            Module.Tick(tick);
    }

    // The percentages that were sent, without repeats
    std::vector<int> TakeSentPercentages()
    {
        std::vector<int> percentages;
        for (const auto data : Bus.SentData)
        {
            if ((data & 0xFF) == 0x11 && (percentages.empty() || percentages.back() != data >> 8)) // CMD1, first channel
                percentages.push_back(data >> 8);
        }

        Bus.ClearCalls();
        return percentages;
    }

    void AssertOnlySent(int percentage, const char* message = nullptr)
    {
        const auto percentages = TakeSentPercentages();
        TEST_ASSERT_EQUAL_MESSAGE(1, percentages.size(), message);
        TEST_ASSERT_EQUAL_MESSAGE(percentage, percentages[0], message);
    }
};

void DimmerFilter_Restart_WasOn_SendsTheSameLevel()
{
    // Arrange
    MockFilterStateStore store;
    store.States["living"] = "[State]\nLevel=40\nOnTimer=Stopped\nCurrent=25\n";
    DimmerAfterRestart dimmer(&store);

    // Act
    dimmer.Poll();

    // Assert
    dimmer.AssertOnlySent(25);
    TEST_ASSERT_TRUE(dimmer.Filter.GetFeedbackOutputPin().lock()->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(40, dimmer.Filter.GetLastOnPercentage());

    WaitTicks(dimmer.Filter, 500);
    dimmer.Poll();
    TEST_ASSERT_TRUE(dimmer.TakeSentPercentages().empty());
    TEST_ASSERT_EQUAL(0, store.Saves);
}

void DimmerFilter_Restart_WasOffOrUnknown_SendsOff()
{
    // The last ones are written by older firmware, or damaged
    for (const char* state : { "Level=40\nCurrent=0\n", "Level=40\n", "Current=101\n", "Current=-5\n", "Current=abc\n", "Current=\n" })
    {
        // Arrange
        MockFilterStateStore store;
        store.States["living"] = std::string("[State]\n") + state;
        DimmerAfterRestart dimmer(&store);

        // Act
        dimmer.Poll();

        // Assert
        dimmer.AssertOnlySent(0, state);
        TEST_ASSERT_EQUAL(0, LevelOf(dimmer.Filter));
    }
}

void DimmerFilter_Restart_ModuleAnswersLater_StillGetsTheLevel()
{
    // Arrange
    MockFilterStateStore store;
    store.States["living"] = "[State]\nLevel=40\nOnTimer=Stopped\nCurrent=0\n";
    DimmerAfterRestart dimmer(&store);
    dimmer.Bus.SucceedsWhenQueueIsEmpty = false;
    dimmer.Poll();
    dimmer.Bus.SucceedsWhenQueueIsEmpty = true;
    dimmer.TakeSentPercentages();

    // Act
    dimmer.Poll();

    // Assert
    dimmer.AssertOnlySent(0);
}

void DimmerFilter_Restart_ToggledBeforeTheFirstTick_SwitchesOff()
{
    // Arrange
    MockFilterStateStore store;
    store.States["living"] = "[State]\nLevel=40\nOnTimer=Stopped\nCurrent=40\n";
    DimmerAfterRestart dimmer(&store);
    dimmer.TakeSentPercentages();

    // Act
    Pulse(dimmer.Filter.GetToggleInputPin());
    WaitTicks(dimmer.Filter, 10);
    dimmer.Poll();

    // Assert
    dimmer.AssertOnlySent(0);
    TEST_ASSERT_EQUAL(0, LevelOf(dimmer.Filter));
}

void DimmerFilter_PowerLost_StaysOff()
{
    for (const char* timer : { "Stopped", "Running" })
    {
        // Arrange
        MockFilterStateStore store;
        store.States["living"] = std::string("[State]\nLevel=40\nOnTimer=") + timer + "\nCurrent=40\n";

        // Act
        DimmerAfterRestart dimmer(&store, true);
        dimmer.Poll();
        WaitTicks(dimmer.Filter, 500);

        // Assert: it does not even light up for a moment
        dimmer.AssertOnlySent(0, timer);
        TEST_ASSERT_EQUAL(40, dimmer.Filter.GetLastOnPercentage());
        TEST_ASSERT_EQUAL(0, LevelOf(dimmer.Filter));
        TEST_ASSERT_EQUAL_STRING("[State]\nLevel=40\nOnTimer=Stopped\nCurrent=0\n", store.States["living"].c_str());
    }
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(DimmerFilter_Constructor_CreatesPins);
    RUN_TEST(DimmerFilter_ToggleInput_ChangesControlOutput);
    RUN_TEST(DimmerFilter_LongPress_DimmsUpward);
    RUN_TEST(DimmerFilter_SecondLongPress_DimsDownward);
    RUN_TEST(DimmerFilter_ThirdLongPress_DimsUpwardAgain);
    RUN_TEST(DimmerFilter_ShortPressesBetweenLongPresses_KeepDimmingDirectionAlternating);
    RUN_TEST(DimmerFilter_LongPressWhenOff_TurnsOnAndDimsUpward);
    RUN_TEST(DimmerFilter_LongPressAtMaximum_DimsDownward);
    RUN_TEST(DimmerFilter_LongPressAtMinimum_DimsUpward);
    RUN_TEST(DimmerFilter_DimmingUpward_StopsAtMaximum);
    RUN_TEST(DimmerFilter_DimmingDownward_StopsAtMinimumAndStaysOn);
    RUN_TEST(DimmerFilter_ShortPressAfterDimming_RestoresDimmedPercentage);
    RUN_TEST(DimmerFilter_OnInput_SwitchesOnAtLastPercentage);
    RUN_TEST(DimmerFilter_OnInput_AlreadyOn_KeepsPercentage);
    RUN_TEST(DimmerFilter_OffInput_SwitchesOffAndStaysOff);
    RUN_TEST(DimmerFilter_OnLevel_IsUsedByOnInputOnly);
    RUN_TEST(DimmerFilter_OnLevel_OutOfRange_IsRejected);
    RUN_TEST(DimmerFilter_Timer_SwitchesOffAfterOnDuration);
    RUN_TEST(DimmerFilter_Timer_DefaultSettings_StaysOn);
    RUN_TEST(DimmerFilter_Timer_NextPulse_RestartsTime);
    RUN_TEST(DimmerFilter_Timer_OnInputHeld_TimeStartsOnRelease);
    RUN_TEST(DimmerFilter_Timer_SwitchedOnByHand_IgnoresOnInput);
    RUN_TEST(DimmerFilter_Timer_DimmedByHandWhileRunning_StaysOn);
    RUN_TEST(DimmerFilter_Timer_SetStateWhileRunning_StaysOn);
    RUN_TEST(DimmerFilter_Timer_SwitchedOffWhileRunning_StopsTimer);

    RUN_TEST(DimmerFilter_State_LongPress_IsSavedOnceAfterwards);
    RUN_TEST(DimmerFilter_State_ManyChanges_AreSavedOnce);
    RUN_TEST(DimmerFilter_State_SwitchingOffAndOn_IsSavedOnceAfterwards);
    RUN_TEST(DimmerFilter_State_InvalidLevel_IsIgnored);
    RUN_TEST(DimmerFilter_State_RunningTimer_SwitchesOnAndOffAgain);
    RUN_TEST(DimmerFilter_State_RunningTimer_SwitchedByHandFirst_DoesNotResume);
    RUN_TEST(DimmerFilter_Restart_WasOn_SendsTheSameLevel);
    RUN_TEST(DimmerFilter_Restart_WasOffOrUnknown_SendsOff);
    RUN_TEST(DimmerFilter_Restart_ToggledBeforeTheFirstTick_SwitchesOff);
    RUN_TEST(DimmerFilter_PowerLost_StaysOff);
    RUN_TEST(DimmerFilter_Restart_ModuleAnswersLater_StillGetsTheLevel);

    return UNITY_END();
}
