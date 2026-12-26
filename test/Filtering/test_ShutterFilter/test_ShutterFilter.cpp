#include <unity.h>
#include <memory>

#include <Filters/ShutterFilter.h>
#include <Modules/RelaisModule.h>

#include <algorithm>

#include "../../Mocks/MockBus.h"

void setUp(void)
{
    // Setup for each test
}

void tearDown(void)
{
    // Cleanup after each test
}

static void Wait(ShutterFilter& filter, int ticks)
{
    for (auto i = 0; i < ticks; i++)
        static_cast<Filter&>(filter).Every100Ms();
}

// After a start, the shutter pauses before it moves in any direction
static void WaitUntilStarted(ShutterFilter& filter)
{
    Wait(filter, ShutterFilter::StartPauseIn100Ms);
}

static bool IsOpening(const ShutterFilter& filter)
{
    return filter.GetOpenOutputPin().lock()->GetStateAs<DigitalValue>();
}

static bool IsClosing(const ShutterFilter& filter)
{
    return filter.GetCloseOutputPin().lock()->GetStateAs<DigitalValue>();
}

static void WaitUntilStopped(ShutterFilter& filter)
{
    // Long enough for two full runs with a pause in between
    for (auto i = 0; i < 1000; i++)
    {
        Wait(filter, 1);
        TEST_ASSERT_FALSE(IsOpening(filter) && IsClosing(filter));
    }
    TEST_ASSERT_FALSE(IsOpening(filter));
    TEST_ASSERT_FALSE(IsClosing(filter));
}

void ShutterFilter_Constructor_CreatesPins()
{
    // Arrange
    ShutterFilter filter;
    WaitUntilStarted(filter);

    // Act
    // Assert
    TEST_ASSERT_EQUAL(5, filter.GetPinCount(PinDirection::Input));
    TEST_ASSERT_EQUAL(2, filter.GetPinCount(PinDirection::Output));

    auto openPin = filter.GetPin(PinDirection::Input, 0).lock();
    auto closePin = filter.GetPin(PinDirection::Input, 1).lock();
    auto stopPin = filter.GetPin(PinDirection::Input, 2).lock();
    auto openFeedbackPin = filter.GetPin(PinDirection::Input, 3).lock();
    auto closeFeedbackPin = filter.GetPin(PinDirection::Input, 4).lock();

    TEST_ASSERT_NOT_NULL(openPin.get());
    TEST_ASSERT_NOT_NULL(closePin.get());
    TEST_ASSERT_NOT_NULL(stopPin.get());
    TEST_ASSERT_NOT_NULL(openFeedbackPin.get());
    TEST_ASSERT_NOT_NULL(closeFeedbackPin.get());

    TEST_ASSERT_EQUAL(DigitalValue(false), openPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), closePin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), stopPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), openFeedbackPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), closeFeedbackPin->GetStateAs<DigitalValue>());

    auto openOutput = filter.GetPin(PinDirection::Output, 0).lock();
    auto closeOutput = filter.GetPin(PinDirection::Output, 1).lock();

    TEST_ASSERT_NOT_NULL(openOutput.get());
    TEST_ASSERT_NOT_NULL(closeOutput.get());

    TEST_ASSERT_EQUAL(DigitalValue(false), openOutput->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), closeOutput->GetStateAs<DigitalValue>());
}

void ShutterFilter_OpenInput_ShortPress_ChangesOpenOutputAndRemains()
{
    // Arrange
    ShutterFilter filter;
    WaitUntilStarted(filter);

    auto openPin = filter.GetPin(PinDirection::Input, 0).lock();
    auto openOutput = filter.GetPin(PinDirection::Output, 0).lock();

    // Act: Set open input to true
    openPin->SetState(DigitalValue(true));

    // Assert: Open output should now be true
    TEST_ASSERT_EQUAL(DigitalValue(true), openOutput->GetStateAs<DigitalValue>());

    // Act: Set open input to false
    openPin->SetState(DigitalValue(false));

    // Assert: Open output should remain true
    TEST_ASSERT_EQUAL(DigitalValue(true), openOutput->GetStateAs<DigitalValue>());
}

void ShutterFilter_OpenInput_LongPress_ChangesOpenOutputAndStops()
{
    // Arrange
    ShutterFilter filter;
    WaitUntilStarted(filter);

    auto openPin = filter.GetPin(PinDirection::Input, 0).lock();
    auto openOutput = filter.GetPin(PinDirection::Output, 0).lock();

    // Act: Set open input to true
    openPin->SetState(DigitalValue(true));

    // Assert: Open output should now be true
    TEST_ASSERT_EQUAL(DigitalValue(true), openOutput->GetStateAs<DigitalValue>());

    // Act: Set open input to false (simulate long press)
    for (auto i = 0; i < 10; i++) static_cast<Filter&>(filter).Every100Ms();
    openPin->SetState(DigitalValue(false));

    // Assert: Open output should now be false
    TEST_ASSERT_EQUAL(DigitalValue(false), openOutput->GetStateAs<DigitalValue>());
}

void ShutterFilter_CloseInput_ShortPress_ChangesCloseOutputAndRemains()
{
    // Arrange
    ShutterFilter filter;
    WaitUntilStarted(filter);

    auto closePin = filter.GetPin(PinDirection::Input, 1).lock();
    auto closeOutput = filter.GetPin(PinDirection::Output, 1).lock();

    // Act: Set close input to true
    closePin->SetState(DigitalValue(true));

    // Assert: Close output should now be true
    TEST_ASSERT_EQUAL(DigitalValue(true), closeOutput->GetStateAs<DigitalValue>());

    // Act: Set close input to false
    closePin->SetState(DigitalValue(false));

    // Assert: Close output should remain true
    TEST_ASSERT_EQUAL(DigitalValue(true), closeOutput->GetStateAs<DigitalValue>());
}

void ShutterFilter_CloseInput_LongPress_ChangesCloseOutputAndStops()
{
    // Arrange
    ShutterFilter filter;
    WaitUntilStarted(filter);

    auto closePin = filter.GetPin(PinDirection::Input, 1).lock();
    auto closeOutput = filter.GetPin(PinDirection::Output, 1).lock();

    // Act: Set close input to true
    closePin->SetState(DigitalValue(true));

    // Assert: Close output should now be true
    TEST_ASSERT_EQUAL(DigitalValue(true), closeOutput->GetStateAs<DigitalValue>());

    // Act: Set close input to false (simulate long press)
    for (auto i = 0; i < 10; i++) static_cast<Filter&>(filter).Every100Ms();
    closePin->SetState(DigitalValue(false));

    // Assert: Close output should now be false
    TEST_ASSERT_EQUAL(DigitalValue(false), closeOutput->GetStateAs<DigitalValue>());
}

void ShutterFilter_OpenWhileClosing_NoFeedback_ReleasesCloseOutput()
{
    // Arrange
    ShutterFilter filter;
    WaitUntilStarted(filter);
    auto openOutput = filter.GetOpenOutputPin().lock();
    auto closeOutput = filter.GetCloseOutputPin().lock();
    filter.Close();

    // Act
    filter.Open();

    // Assert: both off at first
    TEST_ASSERT_EQUAL(DigitalValue(false), openOutput->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), closeOutput->GetStateAs<DigitalValue>());

    // Act: wait for the motor to rest
    Wait(filter, ShutterFilter::ReversePauseIn100Ms);

    // Assert
    TEST_ASSERT_EQUAL(DigitalValue(true), openOutput->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), closeOutput->GetStateAs<DigitalValue>());
}

void ShutterFilter_CloseWhileOpening_NoFeedback_ReleasesOpenOutput()
{
    // Arrange
    ShutterFilter filter;
    WaitUntilStarted(filter);
    auto openOutput = filter.GetOpenOutputPin().lock();
    auto closeOutput = filter.GetCloseOutputPin().lock();
    filter.Open();

    // Act
    filter.Close();

    // Assert: both off at first
    TEST_ASSERT_EQUAL(DigitalValue(false), openOutput->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), closeOutput->GetStateAs<DigitalValue>());

    // Act: wait for the motor to rest
    Wait(filter, ShutterFilter::ReversePauseIn100Ms);

    // Assert
    TEST_ASSERT_EQUAL(DigitalValue(false), openOutput->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(true), closeOutput->GetStateAs<DigitalValue>());
}

void ShutterFilter_ReversalViaInputPins_NoFeedback_NeverDrivesBothOutputs()
{
    // Arrange
    ShutterFilter filter;
    WaitUntilStarted(filter);
    auto openPin = filter.GetOpenInputPin().lock();
    auto closePin = filter.GetCloseInputPin().lock();
    auto openOutput = filter.GetOpenOutputPin().lock();
    auto closeOutput = filter.GetCloseOutputPin().lock();

    // Act: short press close, then short press open
    closePin->SetState(DigitalValue(true));
    closePin->SetState(DigitalValue(false));
    openPin->SetState(DigitalValue(true));

    // Assert: both off at first
    TEST_ASSERT_EQUAL(DigitalValue(false), openOutput->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), closeOutput->GetStateAs<DigitalValue>());

    // Act: wait for the motor to rest
    Wait(filter, ShutterFilter::ReversePauseIn100Ms);

    // Assert
    TEST_ASSERT_EQUAL(DigitalValue(true), openOutput->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), closeOutput->GetStateAs<DigitalValue>());
}

void ShutterFilter_OpenWhileClosing_WithFeedback_WaitsForCloseFeedbackToDrop()
{
    // Arrange
    ShutterFilter filter;
    WaitUntilStarted(filter);
    auto closeFeedbackPin = filter.GetCloseFeedbackInputPin().lock();
    auto openOutput = filter.GetOpenOutputPin().lock();
    auto closeOutput = filter.GetCloseOutputPin().lock();
    filter.Close();
    closeFeedbackPin->SetState(DigitalValue(true)); // Close relay reports active

    // Act
    filter.Open();

    // Assert: close released, open not yet energized
    TEST_ASSERT_EQUAL(DigitalValue(false), closeOutput->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), openOutput->GetStateAs<DigitalValue>());

    // Act: close relay reports released
    closeFeedbackPin->SetState(DigitalValue(false));

    // Assert: the pause only starts now
    TEST_ASSERT_EQUAL(DigitalValue(false), openOutput->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), closeOutput->GetStateAs<DigitalValue>());

    // Act
    Wait(filter, ShutterFilter::ReversePauseIn100Ms);

    // Assert: open now energized
    TEST_ASSERT_EQUAL(DigitalValue(true), openOutput->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), closeOutput->GetStateAs<DigitalValue>());
}

void ShutterFilter_CloseWhileOpening_WithFeedback_WaitsForOpenFeedbackToDrop()
{
    // Arrange
    ShutterFilter filter;
    WaitUntilStarted(filter);
    auto openFeedbackPin = filter.GetOpenFeedbackInputPin().lock();
    auto openOutput = filter.GetOpenOutputPin().lock();
    auto closeOutput = filter.GetCloseOutputPin().lock();
    filter.Open();
    openFeedbackPin->SetState(DigitalValue(true)); // Open relay reports active

    // Act
    filter.Close();

    // Assert: open released, close not yet energized
    TEST_ASSERT_EQUAL(DigitalValue(false), openOutput->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), closeOutput->GetStateAs<DigitalValue>());

    // Act: open relay reports released
    openFeedbackPin->SetState(DigitalValue(false));

    // Assert: the pause only starts now
    TEST_ASSERT_EQUAL(DigitalValue(false), openOutput->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), closeOutput->GetStateAs<DigitalValue>());

    // Act
    Wait(filter, ShutterFilter::ReversePauseIn100Ms);

    // Assert: close now energized
    TEST_ASSERT_EQUAL(DigitalValue(false), openOutput->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(true), closeOutput->GetStateAs<DigitalValue>());
}

void ShutterFilter_Reversal_WithStuckFeedback_NeverSwitchesOn()
{
    // Arrange
    ShutterFilter filter;
    WaitUntilStarted(filter);
    filter.Close();
    filter.GetCloseFeedbackInputPin().lock()->SetState(DigitalValue(true));

    // Act
    filter.Open();
    Wait(filter, 100);

    // Assert
    TEST_ASSERT_FALSE(IsOpening(filter));
    TEST_ASSERT_FALSE(IsClosing(filter));
}

void ShutterFilter_Reversal_AfterStop_StillPauses()
{
    // Arrange
    ShutterFilter filter;
    WaitUntilStarted(filter);
    filter.Close();
    filter.Stop();

    // Act
    filter.Open();

    // Assert
    Wait(filter, ShutterFilter::ReversePauseIn100Ms - 1);
    TEST_ASSERT_FALSE(IsOpening(filter));
    Wait(filter, 1);
    TEST_ASSERT_TRUE(IsOpening(filter));
}

void ShutterFilter_SameDirectionAfterStop_DoesNotPause()
{
    // Arrange
    ShutterFilter filter;
    WaitUntilStarted(filter);
    filter.Open();
    filter.Stop();

    // Act
    filter.Open();

    // Assert
    TEST_ASSERT_TRUE(IsOpening(filter));
}

void ShutterFilter_Stop_DuringPause_CancelsTheReversal()
{
    // Arrange
    ShutterFilter filter;
    WaitUntilStarted(filter);
    filter.Close();
    filter.Open();

    // Act
    filter.Stop();
    Wait(filter, 100);

    // Assert
    TEST_ASSERT_FALSE(IsOpening(filter));
    TEST_ASSERT_FALSE(IsClosing(filter));
}

void ShutterFilter_RunTime_NotSet_StopsAfterTheDefault()
{
    // Arrange
    ShutterFilter filter;
    WaitUntilStarted(filter);
    filter.Open();

    // Act & Assert
    Wait(filter, ShutterFilter::DefaultRunTimeIn100Ms - 1);
    TEST_ASSERT_TRUE(IsOpening(filter));
    Wait(filter, 1);
    TEST_ASSERT_FALSE(IsOpening(filter));
    TEST_ASSERT_FALSE(filter.GetPosition().has_value());
}

void ShutterFilter_RunTime_Set_StopsABitLater()
{
    // Arrange
    ShutterFilter filter;
    WaitUntilStarted(filter);
    TEST_ASSERT_TRUE(filter.TryApplySettings("OpenTime:20,CloseTime:10"));

    // Act & Assert: opening takes 20 s, plus 10 %
    filter.Open();
    Wait(filter, 200);
    TEST_ASSERT_TRUE(IsOpening(filter));
    Wait(filter, 21);
    TEST_ASSERT_FALSE(IsOpening(filter));

    // Act & Assert: closing takes 10 s, plus 10 %
    filter.Close();
    Wait(filter, ShutterFilter::ReversePauseIn100Ms + 100);
    TEST_ASSERT_TRUE(IsClosing(filter));
    Wait(filter, 11);
    TEST_ASSERT_FALSE(IsClosing(filter));
}

void ShutterFilter_RunTime_IsLimitedWhileAButtonStaysPressed()
{
    // Arrange
    ShutterFilter filter;
    WaitUntilStarted(filter);
    TEST_ASSERT_TRUE(filter.TryApplySettings("OpenTime:10"));

    // Act
    filter.GetOpenInputPin().lock()->SetState(DigitalValue(true));
    Wait(filter, 200);

    // Assert
    TEST_ASSERT_FALSE(IsOpening(filter));
}

void ShutterFilter_Position_NeedsBothTimes()
{
    // Arrange
    ShutterFilter filter;
    WaitUntilStarted(filter);

    // Act & Assert
    TEST_ASSERT_FALSE(filter.SupportsPosition());
    TEST_ASSERT_TRUE(filter.TryApplySettings("OpenTime:10"));
    TEST_ASSERT_FALSE(filter.SupportsPosition());
    filter.SetPosition(50);
    TEST_ASSERT_FALSE(IsOpening(filter));
    TEST_ASSERT_FALSE(IsClosing(filter));
    TEST_ASSERT_TRUE(filter.TryApplySettings("OpenTime:10,CloseTime:10"));
    TEST_ASSERT_TRUE(filter.SupportsPosition());
}

void ShutterFilter_Position_IsKnownAfterAFullRun()
{
    // Arrange
    ShutterFilter filter;
    WaitUntilStarted(filter);
    TEST_ASSERT_TRUE(filter.TryApplySettings("OpenTime:20,CloseTime:10"));

    // Act & Assert: stopped halfway, so it can be anywhere
    filter.Close();
    Wait(filter, 50);
    filter.Stop();
    TEST_ASSERT_FALSE(filter.GetPosition().has_value());

    // Act & Assert: closed all the way
    filter.Close();
    WaitUntilStopped(filter);
    TEST_ASSERT_EQUAL(0, filter.GetPosition().value());

    // Act & Assert: 5 of the 20 seconds
    filter.Open();
    Wait(filter, 50);
    filter.Stop();
    TEST_ASSERT_UINT8_WITHIN(1, 25, filter.GetPosition().value());
}

void ShutterFilter_SetPosition_MovesFromTheKnownPosition()
{
    // Arrange
    ShutterFilter filter;
    WaitUntilStarted(filter);
    TEST_ASSERT_TRUE(filter.TryApplySettings("OpenTime:20,CloseTime:10"));
    filter.Close();
    WaitUntilStopped(filter);

    // Act & Assert: up
    filter.SetPosition(70);
    TEST_ASSERT_TRUE(IsOpening(filter));
    WaitUntilStopped(filter);
    TEST_ASSERT_EQUAL(70, filter.GetPosition().value());

    // Act & Assert: down
    filter.SetPosition(30);
    TEST_ASSERT_FALSE(IsOpening(filter));
    WaitUntilStopped(filter);
    TEST_ASSERT_EQUAL(30, filter.GetPosition().value());

    // Act & Assert: already there
    filter.SetPosition(30);
    TEST_ASSERT_FALSE(IsOpening(filter));
    TEST_ASSERT_FALSE(IsClosing(filter));
}

void ShutterFilter_SetPosition_WithoutAKnownPosition_FirstGoesToTheNearestEnd()
{
    // Arrange
    ShutterFilter filter;
    WaitUntilStarted(filter);
    TEST_ASSERT_TRUE(filter.TryApplySettings("OpenTime:20,CloseTime:10"));

    // Act
    filter.SetPosition(80);

    // Assert
    TEST_ASSERT_TRUE(IsOpening(filter));
    Wait(filter, 221);
    TEST_ASSERT_EQUAL(100, filter.GetPosition().value());
    TEST_ASSERT_FALSE(IsOpening(filter));
    WaitUntilStopped(filter);
    TEST_ASSERT_EQUAL(80, filter.GetPosition().value());
}

void ShutterFilter_SetPosition_AllTheWay_RunsTheFullTime()
{
    // Arrange: thinks that it is almost closed
    ShutterFilter filter;
    WaitUntilStarted(filter);
    TEST_ASSERT_TRUE(filter.TryApplySettings("OpenTime:20,CloseTime:10"));
    filter.Close();
    WaitUntilStopped(filter);
    filter.SetPosition(10);
    WaitUntilStopped(filter);

    // Act
    filter.SetPosition(0);
    Wait(filter, 100);

    // Assert: a position that has drifted is corrected
    TEST_ASSERT_TRUE(IsClosing(filter));
    WaitUntilStopped(filter);
    TEST_ASSERT_EQUAL(0, filter.GetPosition().value());
}

void ShutterFilter_SetPosition_ButtonTakesOver()
{
    // Arrange
    ShutterFilter filter;
    WaitUntilStarted(filter);
    TEST_ASSERT_TRUE(filter.TryApplySettings("OpenTime:20,CloseTime:10"));
    filter.Close();
    WaitUntilStopped(filter);
    filter.SetPosition(50);
    Wait(filter, 10);

    // Act: short press on open
    auto openPin = filter.GetOpenInputPin().lock();
    openPin->SetState(DigitalValue(true));
    openPin->SetState(DigitalValue(false));
    WaitUntilStopped(filter);

    // Assert: goes all the way instead of stopping at 50 %
    TEST_ASSERT_EQUAL(100, filter.GetPosition().value());
}

// Commands of a relay module, for the relay with this index
static uint16_t RelayOn(int index) { return 0x01 | (index << 4); }
static uint16_t RelayOff(int index) { return 0x02 | (index << 4); }

static long CountSent(const MockBus& bus, uint16_t command)
{
    return std::count(bus.SentData.begin(), bus.SentData.end(), command);
}

// The relays keep their state while the controller restarts, so one of them can still be on
struct ShutterAfterRestart
{
    MockBus Bus;
    RelaisModule Module { Bus, 0x10, 8 };
    ShutterFilter Filter;

    ShutterAfterRestart()
    {
        Bus.SucceedsWhenQueueIsEmpty = true;
        TEST_ASSERT_TRUE(Pin::Connect(Module.GetPin(PinDirection::Input, 0), Filter.GetOpenOutputPin()));
        TEST_ASSERT_TRUE(Pin::Connect(Module.GetPin(PinDirection::Input, 1), Filter.GetCloseOutputPin()));
    }

    void Poll() { Module.Tick(0); }

    bool WasReleasedBeforeSwitchingOn(int released, int switchedOn) const
    {
        const auto& sent = Bus.SentData;
        const auto off = std::find(sent.begin(), sent.end(), RelayOff(released));
        const auto on = std::find(sent.begin(), sent.end(), RelayOn(switchedOn));
        return off != sent.end() && on != sent.end() && off < on;
    }
};

void ShutterFilter_Restart_ReleasesBothOutputsOnce()
{
    // Arrange
    ShutterAfterRestart shutter;

    // Act
    for (auto i = 0; i < 5; i++)
    {
        Wait(shutter.Filter, 20);
        shutter.Poll();
    }

    // Assert
    TEST_ASSERT_EQUAL(1, CountSent(shutter.Bus, RelayOff(0)));
    TEST_ASSERT_EQUAL(1, CountSent(shutter.Bus, RelayOff(1)));
    TEST_ASSERT_EQUAL(0, CountSent(shutter.Bus, RelayOn(0)));
    TEST_ASSERT_EQUAL(0, CountSent(shutter.Bus, RelayOn(1)));
}

void ShutterFilter_Restart_ButtonBeforeTheFirstTick_FirstReleasesAndPauses()
{
    for (const bool open : { true, false })
    {
        // Arrange
        ShutterAfterRestart shutter;

        // Act
        const auto button = open ? shutter.Filter.GetOpenInputPin() : shutter.Filter.GetCloseInputPin();
        button.lock()->SetState(DigitalValue(true));
        button.lock()->SetState(DigitalValue(false));
        shutter.Poll();
        shutter.Poll();

        // Assert: It is not known in which direction the motor still turns
        TEST_ASSERT_EQUAL(1, CountSent(shutter.Bus, RelayOff(0)));
        TEST_ASSERT_EQUAL(1, CountSent(shutter.Bus, RelayOff(1)));
        Wait(shutter.Filter, ShutterFilter::StartPauseIn100Ms - 1);
        TEST_ASSERT_FALSE(IsOpening(shutter.Filter) || IsClosing(shutter.Filter));

        Wait(shutter.Filter, 1);
        TEST_ASSERT_EQUAL(open, IsOpening(shutter.Filter));
        TEST_ASSERT_EQUAL(!open, IsClosing(shutter.Filter));
        TEST_ASSERT_EQUAL(1, CountSent(shutter.Bus, RelayOn(open ? 0 : 1)));
    }
}

void ShutterFilter_Restart_ModuleAnswersLater_ReleasesBeforeSwitchingOn()
{
    for (const bool open : { true, false })
    {
        // Arrange: the module does not answer yet
        ShutterAfterRestart shutter;
        shutter.Bus.SucceedsWhenQueueIsEmpty = false;
        open ? shutter.Filter.Open() : shutter.Filter.Close();
        Wait(shutter.Filter, 100);
        shutter.Poll();
        shutter.Bus.ClearCalls();
        shutter.Bus.SucceedsWhenQueueIsEmpty = true;

        // Act
        shutter.Poll();
        shutter.Poll();

        // Assert
        TEST_ASSERT_TRUE(shutter.WasReleasedBeforeSwitchingOn(open ? 1 : 0, open ? 0 : 1));
    }
}

void ShutterFilter_Reversal_ReleaseGetsLost_ReleasesBeforeSwitchingOn()
{
    for (const bool open : { true, false })
    {
        // Arrange
        ShutterAfterRestart shutter;
        shutter.Poll();
        shutter.Poll();
        WaitUntilStarted(shutter.Filter);
        open ? shutter.Filter.Close() : shutter.Filter.Open();
        TEST_ASSERT_EQUAL(1, CountSent(shutter.Bus, RelayOn(open ? 1 : 0)));

        // Act
        shutter.Bus.SucceedsWhenQueueIsEmpty = false;
        open ? shutter.Filter.Open() : shutter.Filter.Close();
        shutter.Bus.SucceedsWhenQueueIsEmpty = true;
        shutter.Bus.ClearCalls();
        Wait(shutter.Filter, 20);

        // Assert
        TEST_ASSERT_EQUAL(0, CountSent(shutter.Bus, RelayOn(open ? 0 : 1)));
        shutter.Poll();
        TEST_ASSERT_TRUE(shutter.WasReleasedBeforeSwitchingOn(open ? 1 : 0, open ? 0 : 1));
    }
}

int main(int argc, char** argv)
{
    UNITY_BEGIN();

    RUN_TEST(ShutterFilter_Constructor_CreatesPins);
    RUN_TEST(ShutterFilter_OpenInput_LongPress_ChangesOpenOutputAndStops);
    RUN_TEST(ShutterFilter_OpenInput_ShortPress_ChangesOpenOutputAndRemains);
    RUN_TEST(ShutterFilter_CloseInput_LongPress_ChangesCloseOutputAndStops);
    RUN_TEST(ShutterFilter_CloseInput_ShortPress_ChangesCloseOutputAndRemains);
    RUN_TEST(ShutterFilter_OpenWhileClosing_NoFeedback_ReleasesCloseOutput);
    RUN_TEST(ShutterFilter_CloseWhileOpening_NoFeedback_ReleasesOpenOutput);
    RUN_TEST(ShutterFilter_ReversalViaInputPins_NoFeedback_NeverDrivesBothOutputs);
    RUN_TEST(ShutterFilter_OpenWhileClosing_WithFeedback_WaitsForCloseFeedbackToDrop);
    RUN_TEST(ShutterFilter_CloseWhileOpening_WithFeedback_WaitsForOpenFeedbackToDrop);
    RUN_TEST(ShutterFilter_Reversal_WithStuckFeedback_NeverSwitchesOn);
    RUN_TEST(ShutterFilter_Reversal_AfterStop_StillPauses);
    RUN_TEST(ShutterFilter_SameDirectionAfterStop_DoesNotPause);
    RUN_TEST(ShutterFilter_Stop_DuringPause_CancelsTheReversal);
    RUN_TEST(ShutterFilter_RunTime_NotSet_StopsAfterTheDefault);
    RUN_TEST(ShutterFilter_RunTime_Set_StopsABitLater);
    RUN_TEST(ShutterFilter_RunTime_IsLimitedWhileAButtonStaysPressed);
    RUN_TEST(ShutterFilter_Position_NeedsBothTimes);
    RUN_TEST(ShutterFilter_Position_IsKnownAfterAFullRun);
    RUN_TEST(ShutterFilter_SetPosition_MovesFromTheKnownPosition);
    RUN_TEST(ShutterFilter_SetPosition_WithoutAKnownPosition_FirstGoesToTheNearestEnd);
    RUN_TEST(ShutterFilter_SetPosition_AllTheWay_RunsTheFullTime);
    RUN_TEST(ShutterFilter_SetPosition_ButtonTakesOver);
    RUN_TEST(ShutterFilter_Restart_ReleasesBothOutputsOnce);
    RUN_TEST(ShutterFilter_Restart_ButtonBeforeTheFirstTick_FirstReleasesAndPauses);
    RUN_TEST(ShutterFilter_Restart_ModuleAnswersLater_ReleasesBeforeSwitchingOn);
    RUN_TEST(ShutterFilter_Reversal_ReleaseGetsLost_ReleasesBeforeSwitchingOn);

    return UNITY_END();
}
