#include <unity.h>

#include <Filters/ClimateFilter.h>
#include <Modules/RelaisModule.h>
#include <PinFactory.h>

#include "../../Mocks/MockBus.h"
#include "../../Mocks/MockFilterStateStore.h"
#include "../../Mocks/MockLocalClock.h"

#include <algorithm>
#include <memory>

namespace
{
    struct Room
    {
        MockLocalClock clock;
        MockFilterStateStore store;
        std::shared_ptr<ClimateFilter> filter = std::make_shared<ClimateFilter>("room", &store, &clock);
        std::shared_ptr<Pin> sensor = PinFactory::CreateOutputPin<TemperatureValue>();
        std::shared_ptr<Pin> day = PinFactory::CreateOutputPin<DigitalValue>();
        std::shared_ptr<Pin> night = PinFactory::CreateOutputPin<DigitalValue>();
        std::shared_ptr<Pin> off = PinFactory::CreateOutputPin<DigitalValue>();
        std::shared_ptr<Pin> automatic = PinFactory::CreateOutputPin<DigitalValue>();
        std::shared_ptr<Pin> valve = PinFactory::CreateInputPin<DigitalValue>();

        Room()
        {
            Pin::Connect(filter->GetPin(PinDirection::Input, 1), day);
            Pin::Connect(filter->GetPin(PinDirection::Input, 2), night);
            Pin::Connect(filter->GetPin(PinDirection::Input, 3), off);
            Pin::Connect(filter->GetPin(PinDirection::Input, 4), automatic);
            Pin::Connect(valve, filter->GetPin(PinDirection::Output, 0));
        }

        void ConnectSensor(float temperature)
        {
            sensor->SetState(TemperatureValue(temperature));
            Pin::Connect(filter->GetPin(PinDirection::Input, 0), sensor);
        }

        void Measure(float temperature) { sensor->SetState(TemperatureValue(temperature)); }

        void Press(const std::shared_ptr<Pin>& button)
        {
            button->SetState(DigitalValue(true));
            button->SetState(DigitalValue(false));
        }

        void Wait(int hundredsOfMs)
        {
            for (int i = 0; i < hundredsOfMs; i++)
                filter->Every100Ms();
        }

        void WaitForSwitchInterval() { Wait(ClimateFilter::MinimumSwitchIntervalIn100Ms); }

        bool ValveOpen() const { return valve->GetStateAs<DigitalValue>(); }
    };
}

void setUp(void)
{
}

void tearDown(void)
{
}

void ClimateFilter_Defaults_HeatOnTheDayPreset()
{
    // Arrange
    Room room;

    // Assert
    TEST_ASSERT_EQUAL(ClimateMode::Heat, room.filter->GetMode());
    TEST_ASSERT_EQUAL(ClimatePreset::Day, room.filter->GetPreset());
    TEST_ASSERT_EQUAL_FLOAT(21.0f, room.filter->GetTargetTemperature());
    TEST_ASSERT_FALSE(room.filter->GetCurrentTemperature().has_value());
}

void ClimateFilter_NoReading_KeepsTheValveClosed()
{
    // Arrange
    Room room;

    // Act
    room.Wait(10);

    // Assert
    TEST_ASSERT_FALSE(room.ValveOpen());
}

void ClimateFilter_OpensHalfADegreeBelowAndClosesHalfADegreeAboveTheTarget()
{
    // Arrange
    Room room;
    room.ConnectSensor(21.0f);
    TEST_ASSERT_FALSE(room.ValveOpen());

    // Act & Assert
    room.Measure(20.5f);
    TEST_ASSERT_TRUE(room.ValveOpen());

    room.WaitForSwitchInterval();
    room.Measure(21.0f);
    room.Wait(1);
    TEST_ASSERT_TRUE(room.ValveOpen());

    room.Measure(21.5f);
    TEST_ASSERT_FALSE(room.ValveOpen());
}

void ClimateFilter_OneStepJitter_NeverSwitchesTheValve()
{
    // Arrange
    Room room;
    room.ConnectSensor(20.5f);
    TEST_ASSERT_TRUE(room.ValveOpen());

    // Act & Assert
    for (int i = 0; i < 10; i++)
    {
        room.WaitForSwitchInterval();
        room.Measure(21.0f);
        room.Measure(20.5f);
        TEST_ASSERT_TRUE(room.ValveOpen());
    }

    room.WaitForSwitchInterval();
    room.Measure(21.5f);
    TEST_ASSERT_FALSE(room.ValveOpen());

    for (int i = 0; i < 10; i++)
    {
        room.WaitForSwitchInterval();
        room.Measure(21.0f);
        room.Measure(21.5f);
        TEST_ASSERT_FALSE(room.ValveOpen());
    }
}

void ClimateFilter_WaitsThreeMinutesBetweenSwitches()
{
    // Arrange
    Room room;
    room.ConnectSensor(20.0f);
    TEST_ASSERT_TRUE(room.ValveOpen());

    // Act
    room.Measure(22.0f);
    room.Wait(ClimateFilter::MinimumSwitchIntervalIn100Ms - 1);

    // Assert
    TEST_ASSERT_TRUE(room.ValveOpen());
    room.Wait(1);
    TEST_ASSERT_FALSE(room.ValveOpen());
}

void ClimateFilter_Buttons_SelectThePresetOrSwitchOff()
{
    // Arrange
    Room room;
    room.ConnectSensor(18.0f);
    TEST_ASSERT_TRUE(room.ValveOpen());

    // Act & Assert
    room.Press(room.night);
    TEST_ASSERT_EQUAL(ClimatePreset::Night, room.filter->GetPreset());
    TEST_ASSERT_EQUAL_FLOAT(17.0f, room.filter->GetTargetTemperature());
    TEST_ASSERT_FALSE(room.ValveOpen());

    room.Press(room.day);
    TEST_ASSERT_TRUE(room.ValveOpen());

    room.Press(room.off);
    TEST_ASSERT_EQUAL(ClimateMode::Off, room.filter->GetMode());
    TEST_ASSERT_EQUAL_FLOAT(ClimateFilter::FrostProtectionTemperature, room.filter->GetTargetTemperature());
    TEST_ASSERT_FALSE(room.ValveOpen());
}

void ClimateFilter_Off_StillProtectsAgainstFrost()
{
    // Arrange
    Room room;
    room.ConnectSensor(10.0f);
    room.Press(room.off);
    TEST_ASSERT_FALSE(room.ValveOpen());

    // Act
    room.WaitForSwitchInterval();
    room.Measure(6.5f);

    // Assert
    TEST_ASSERT_TRUE(room.ValveOpen());
}

void ClimateFilter_TargetOverride_LastsUntilTheNextPreset()
{
    // Arrange
    Room room;
    room.ConnectSensor(21.5f);

    // Act & Assert
    room.filter->SetTargetTemperature(23.0f);
    TEST_ASSERT_EQUAL_FLOAT(23.0f, room.filter->GetTargetTemperature());
    TEST_ASSERT_TRUE(room.ValveOpen());

    room.Press(room.day);
    TEST_ASSERT_EQUAL_FLOAT(21.0f, room.filter->GetTargetTemperature());
    TEST_ASSERT_FALSE(room.ValveOpen());
}

void ClimateFilter_TargetOverride_IsRoundedAndClamped()
{
    // Arrange
    Room room;

    // Act & Assert
    room.filter->SetTargetTemperature(22.3f);
    TEST_ASSERT_EQUAL_FLOAT(22.5f, room.filter->GetTargetTemperature());

    room.filter->SetTargetTemperature(50.0f);
    TEST_ASSERT_EQUAL_FLOAT(ClimateFilter::MaxTemperature, room.filter->GetTargetTemperature());
}

void ClimateFilter_SensorDisconnected_ClosesTheValve()
{
    // Arrange
    Room room;
    room.ConnectSensor(19.0f);
    TEST_ASSERT_TRUE(room.ValveOpen());
    room.WaitForSwitchInterval();

    // Act
    Pin::Disconnect(room.filter->GetPin(PinDirection::Input, 0), room.sensor);

    // Assert
    TEST_ASSERT_FALSE(room.filter->GetCurrentTemperature().has_value());
    TEST_ASSERT_FALSE(room.ValveOpen());
}

void ClimateFilter_TemperatureBecomesUnknown_ClosesTheValveUntilTheNextReading()
{
    // Arrange
    Room room;
    room.ConnectSensor(18.0f);
    TEST_ASSERT_TRUE(room.ValveOpen());
    room.WaitForSwitchInterval();

    // Act & Assert
    room.sensor->SetState(TemperatureValue());
    TEST_ASSERT_FALSE(room.filter->GetCurrentTemperature().has_value());
    TEST_ASSERT_FALSE(room.ValveOpen());

    room.WaitForSwitchInterval();
    TEST_ASSERT_FALSE(room.ValveOpen());

    room.Measure(18.0f);
    TEST_ASSERT_TRUE(room.ValveOpen());
}

void ClimateFilter_FirstReadingOfZeroDegrees_OpensTheValve()
{
    // Arrange
    Room room;
    Pin::Connect(room.filter->GetPin(PinDirection::Input, 0), room.sensor);
    TEST_ASSERT_FALSE(room.ValveOpen());

    // Act
    room.Measure(0.0f);

    // Assert
    TEST_ASSERT_TRUE(room.ValveOpen());
}

void ClimateFilter_Settings_SetThePresetTemperatures()
{
    // Arrange
    Room room;

    // Act
    const bool applied = room.filter->TryApplySettings("DayTemperature:22.5, NightTemperature:16");

    // Assert
    TEST_ASSERT_TRUE(applied);
    TEST_ASSERT_EQUAL_FLOAT(22.5f, room.filter->GetTargetTemperature());
    TEST_ASSERT_EQUAL_STRING("DayTemperature:22.5,NightTemperature:16", room.filter->FormatSettings().c_str());
}

void ClimateFilter_Settings_InvalidValues_ChangeNothing()
{
    // Arrange
    Room room;

    // Act & Assert
    TEST_ASSERT_FALSE(room.filter->TryApplySettings("NightTemperature:16,DayTemperature:22.3"));
    TEST_ASSERT_FALSE(room.filter->TryApplySettings("NightTemperature:16,DayTemperature:40"));
    TEST_ASSERT_FALSE(room.filter->TryApplySettings("NightTemperature:16,Humidity:50"));
    TEST_ASSERT_FALSE(room.filter->TryApplySettings("NightTemperature:16,DayTemperature"));
    TEST_ASSERT_FALSE(room.filter->TryApplySettings("NightTemperature:16,DayTemperature:warm"));
    TEST_ASSERT_EQUAL_STRING("DayTemperature:21,NightTemperature:17", room.filter->FormatSettings().c_str());
}

void ClimateFilter_Settings_EmptyKeepsTheCurrentValues()
{
    // Arrange
    Room room;
    room.filter->TryApplySettings("DayTemperature:20");

    // Act & Assert
    TEST_ASSERT_TRUE(room.filter->TryApplySettings(""));
    TEST_ASSERT_TRUE(room.filter->TryApplySettings("NightTemperature:15"));
    TEST_ASSERT_EQUAL_STRING("DayTemperature:20,NightTemperature:15", room.filter->FormatSettings().c_str());
}

void ClimateFilter_State_IsLoadedWhenCreated()
{
    // Arrange
    MockFilterStateStore store;
    store.States["room"] = "[State]\nMode=Off\nPreset=Night\n";

    // Act
    ClimateFilter filter("room", &store);

    // Assert
    TEST_ASSERT_EQUAL(ClimateMode::Off, filter.GetMode());
    TEST_ASSERT_EQUAL(ClimatePreset::Night, filter.GetPreset());
}

void ClimateFilter_State_IgnoresWhatItDoesNotKnow()
{
    // Arrange
    MockFilterStateStore store;
    store.States["room"] = "[State]\nMode=Cool\nPreset=Night\nFan=High\n";

    // Act
    ClimateFilter filter("room", &store);

    // Assert
    TEST_ASSERT_EQUAL(ClimateMode::Heat, filter.GetMode());
    TEST_ASSERT_EQUAL(ClimatePreset::Night, filter.GetPreset());
}

void ClimateFilter_State_IsSavedOnANewModeOrPreset()
{
    // Arrange
    MockFilterStateStore store;
    ClimateFilter filter("room", &store);

    // Act & Assert
    filter.SetPreset(ClimatePreset::Day);
    filter.SetMode(ClimateMode::Heat);
    filter.SetTargetTemperature(23.0f);
    TEST_ASSERT_EQUAL(0, store.Saves);

    filter.SetPreset(ClimatePreset::Night);
    TEST_ASSERT_EQUAL(1, store.Saves);
    TEST_ASSERT_EQUAL_STRING("[State]\nMode=Heat\nPreset=Night\n", store.States["room"].c_str());

    filter.SetMode(ClimateMode::Off);
    TEST_ASSERT_EQUAL(2, store.Saves);
    TEST_ASSERT_EQUAL_STRING("[State]\nMode=Off\nPreset=Night\n", store.States["room"].c_str());

    filter.SetPreset(ClimatePreset::Night);
    TEST_ASSERT_EQUAL(3, store.Saves);
}

// Weekdays warm from 05:45 to 08:00
static constexpr char BathroomSchedule[] = "12345 05:45 Day,12345 08:00 Night";

void ClimateFilter_Auto_FollowsTheSchedule()
{
    // Arrange: Tuesday, before the alarm clock
    Room room;
    room.ConnectSensor(18.0f);
    TEST_ASSERT_TRUE(room.filter->TrySetSchedule(BathroomSchedule));
    room.clock.Set(1, 5, 44);

    // Act & Assert
    room.Press(room.automatic);
    TEST_ASSERT_EQUAL(ClimateMode::Auto, room.filter->GetMode());
    TEST_ASSERT_EQUAL(ClimatePreset::Night, room.filter->GetPreset());
    TEST_ASSERT_FALSE(room.ValveOpen());

    room.clock.Set(1, 5, 45);
    room.WaitForSwitchInterval();
    TEST_ASSERT_EQUAL(ClimatePreset::Day, room.filter->GetPreset());
    TEST_ASSERT_TRUE(room.ValveOpen());

    room.clock.Set(1, 8, 0);
    room.WaitForSwitchInterval();
    TEST_ASSERT_EQUAL(ClimateMode::Auto, room.filter->GetMode());
    TEST_ASSERT_EQUAL_FLOAT(17.0f, room.filter->GetTargetTemperature());
    TEST_ASSERT_FALSE(room.ValveOpen());
}

void ClimateFilter_Auto_NewSchedule_IsFollowedAtOnce()
{
    // Arrange: the new schedule switches at the same time, but to the other preset
    Room room;
    room.filter->TrySetSchedule("1 06:00 Day");
    room.clock.Set(0, 12, 0);
    room.filter->SetMode(ClimateMode::Auto);
    TEST_ASSERT_EQUAL(ClimatePreset::Day, room.filter->GetPreset());

    // Act
    room.filter->TrySetSchedule("1 06:00 Night");
    room.Wait(1);

    // Assert
    TEST_ASSERT_EQUAL(ClimatePreset::Night, room.filter->GetPreset());
}

void ClimateFilter_NotInAuto_IgnoresTheSchedule()
{
    // Arrange
    Room room;
    room.filter->TrySetSchedule(BathroomSchedule);
    room.clock.Set(1, 12, 0);

    // Act
    room.Wait(1);

    // Assert
    TEST_ASSERT_EQUAL(ClimateMode::Heat, room.filter->GetMode());
    TEST_ASSERT_EQUAL(ClimatePreset::Day, room.filter->GetPreset());
}

void ClimateFilter_Auto_ButtonsLeaveItUntilItIsChosenAgain()
{
    // Arrange
    Room room;
    room.filter->TrySetSchedule(BathroomSchedule);
    room.clock.Set(1, 12, 0);
    room.Press(room.automatic);

    // Act & Assert
    room.Press(room.day);
    room.clock.Set(2, 8, 0);
    room.Wait(1);
    TEST_ASSERT_EQUAL(ClimateMode::Heat, room.filter->GetMode());
    TEST_ASSERT_EQUAL(ClimatePreset::Day, room.filter->GetPreset());

    room.Press(room.automatic);
    TEST_ASSERT_EQUAL(ClimatePreset::Night, room.filter->GetPreset());

    room.Press(room.off);
    room.clock.Set(3, 5, 45);
    room.Wait(1);
    TEST_ASSERT_EQUAL(ClimateMode::Off, room.filter->GetMode());
}

void ClimateFilter_Auto_TargetOverride_LastsUntilTheNextSwitchTime()
{
    // Arrange: the second switch time selects the preset that is already active
    Room room;
    room.filter->TrySetSchedule("1 06:00 Day,1 09:00 Day");
    room.clock.Set(0, 7, 0);
    room.Press(room.automatic);

    // Act & Assert
    room.filter->SetTargetTemperature(23.0f);
    room.clock.Set(0, 8, 59);
    room.Wait(1);
    TEST_ASSERT_EQUAL_FLOAT(23.0f, room.filter->GetTargetTemperature());

    room.clock.Set(0, 9, 0);
    room.Wait(1);
    TEST_ASSERT_EQUAL_FLOAT(21.0f, room.filter->GetTargetTemperature());
}

void ClimateFilter_Auto_TimeNotKnown_KeepsThePresetUntilItIs()
{
    // Arrange
    Room room;
    room.filter->TrySetSchedule(BathroomSchedule);
    room.Press(room.automatic);
    room.filter->SetTargetTemperature(23.0f);

    // Act & Assert
    room.Wait(1);
    TEST_ASSERT_EQUAL(ClimatePreset::Day, room.filter->GetPreset());

    room.clock.Set(1, 12, 0);
    room.Wait(1);
    TEST_ASSERT_EQUAL(ClimatePreset::Night, room.filter->GetPreset());
    TEST_ASSERT_EQUAL_FLOAT(23.0f, room.filter->GetTargetTemperature());
}

void ClimateFilter_Auto_WithoutSchedule_KeepsThePreset()
{
    // Arrange
    Room room;
    room.clock.Set(1, 12, 0);
    room.Press(room.night);

    // Act
    room.Press(room.automatic);
    room.Wait(1);

    // Assert
    TEST_ASSERT_EQUAL(ClimateMode::Auto, room.filter->GetMode());
    TEST_ASSERT_EQUAL(ClimatePreset::Night, room.filter->GetPreset());
}

void ClimateFilter_Auto_IsSavedAndRestored()
{
    // Arrange
    Room room;
    room.filter->TrySetSchedule(BathroomSchedule);
    room.clock.Set(1, 6, 0);

    // Act & Assert: saves when auto is chosen and at a switch time, not in between
    room.Press(room.automatic);
    room.Wait(100);
    TEST_ASSERT_EQUAL(1, room.store.Saves);
    TEST_ASSERT_EQUAL_STRING("[State]\nMode=Auto\nPreset=Day\n", room.store.States["room"].c_str());

    room.clock.Set(1, 8, 0);
    room.Wait(100);
    TEST_ASSERT_EQUAL(2, room.store.Saves);

    // Act & Assert: without the time, a restart keeps the last preset
    ClimateFilter restarted("room", &room.store);
    TEST_ASSERT_EQUAL(ClimateMode::Auto, restarted.GetMode());
    TEST_ASSERT_EQUAL(ClimatePreset::Night, restarted.GetPreset());
}

void ClimateFilter_InvalidSchedule_KeepsTheOldOne()
{
    // Arrange
    Room room;
    room.filter->TrySetSchedule(BathroomSchedule);

    // Act & Assert
    TEST_ASSERT_FALSE(room.filter->TrySetSchedule("12345 05:45 Warm"));
    TEST_ASSERT_EQUAL_STRING(BathroomSchedule, room.filter->GetSchedule().Format().c_str());
}

// Commands of a relay module, for the relay with this index
static uint16_t RelayOn(int index) { return 0x01 | (index << 4); }
static uint16_t RelayOff(int index) { return 0x02 | (index << 4); }

static long CountSent(const MockBus& bus, uint16_t command)
{
    return std::count(bus.SentData.begin(), bus.SentData.end(), command);
}

// The valve can still be open from before the restart
void ClimateFilter_Restart_WarmRoom_ClosesTheValveOnce()
{
    // Arrange
    MockBus bus;
    bus.SucceedsWhenQueueIsEmpty = true;
    RelaisModule module(bus, 0x10, 8);
    Room room;
    TEST_ASSERT_TRUE(Pin::Connect(module.GetPin(PinDirection::Input, 0), room.filter->GetPin(PinDirection::Output, 0)));

    // Act
    module.Tick(0);
    room.ConnectSensor(21.0f);
    room.Wait(100);
    module.Tick(0);
    module.Tick(0);

    // Assert
    TEST_ASSERT_EQUAL(1, CountSent(bus, RelayOff(0)));
    TEST_ASSERT_EQUAL(0, CountSent(bus, RelayOn(0)));
}

void ClimateFilter_Restart_ColdRoom_OpensTheValveWithTheFirstTemperature()
{
    // Arrange
    MockBus bus;
    bus.SucceedsWhenQueueIsEmpty = true;
    RelaisModule module(bus, 0x10, 8);
    Room room;
    TEST_ASSERT_TRUE(Pin::Connect(module.GetPin(PinDirection::Input, 0), room.filter->GetPin(PinDirection::Output, 0)));
    module.Tick(0);

    // Act
    room.ConnectSensor(18.0f);

    // Assert: without waiting for the minimum time between two switches
    TEST_ASSERT_EQUAL(RelayOn(0), bus.LastExchangeData);
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(ClimateFilter_Defaults_HeatOnTheDayPreset);
    RUN_TEST(ClimateFilter_NoReading_KeepsTheValveClosed);
    RUN_TEST(ClimateFilter_OpensHalfADegreeBelowAndClosesHalfADegreeAboveTheTarget);
    RUN_TEST(ClimateFilter_OneStepJitter_NeverSwitchesTheValve);
    RUN_TEST(ClimateFilter_WaitsThreeMinutesBetweenSwitches);
    RUN_TEST(ClimateFilter_Buttons_SelectThePresetOrSwitchOff);
    RUN_TEST(ClimateFilter_Off_StillProtectsAgainstFrost);
    RUN_TEST(ClimateFilter_TargetOverride_LastsUntilTheNextPreset);
    RUN_TEST(ClimateFilter_TargetOverride_IsRoundedAndClamped);
    RUN_TEST(ClimateFilter_SensorDisconnected_ClosesTheValve);
    RUN_TEST(ClimateFilter_TemperatureBecomesUnknown_ClosesTheValveUntilTheNextReading);
    RUN_TEST(ClimateFilter_FirstReadingOfZeroDegrees_OpensTheValve);
    RUN_TEST(ClimateFilter_Settings_SetThePresetTemperatures);
    RUN_TEST(ClimateFilter_Settings_InvalidValues_ChangeNothing);
    RUN_TEST(ClimateFilter_Settings_EmptyKeepsTheCurrentValues);
    RUN_TEST(ClimateFilter_State_IsLoadedWhenCreated);
    RUN_TEST(ClimateFilter_State_IgnoresWhatItDoesNotKnow);
    RUN_TEST(ClimateFilter_State_IsSavedOnANewModeOrPreset);
    RUN_TEST(ClimateFilter_Auto_FollowsTheSchedule);
    RUN_TEST(ClimateFilter_Auto_NewSchedule_IsFollowedAtOnce);
    RUN_TEST(ClimateFilter_NotInAuto_IgnoresTheSchedule);
    RUN_TEST(ClimateFilter_Auto_ButtonsLeaveItUntilItIsChosenAgain);
    RUN_TEST(ClimateFilter_Auto_TargetOverride_LastsUntilTheNextSwitchTime);
    RUN_TEST(ClimateFilter_Auto_TimeNotKnown_KeepsThePresetUntilItIs);
    RUN_TEST(ClimateFilter_Auto_WithoutSchedule_KeepsThePreset);
    RUN_TEST(ClimateFilter_Auto_IsSavedAndRestored);
    RUN_TEST(ClimateFilter_InvalidSchedule_KeepsTheOldOne);
    RUN_TEST(ClimateFilter_Restart_WarmRoom_ClosesTheValveOnce);
    RUN_TEST(ClimateFilter_Restart_ColdRoom_OpensTheValveWithTheFirstTemperature);

    return UNITY_END();
}
