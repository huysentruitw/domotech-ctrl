#include <unity.h>

#include <Filters/HeatingSourceFilter.h>
#include <Modules/RelaisModule.h>
#include <PinFactory.h>

#include "../../Mocks/MockBus.h"

#include <algorithm>
#include <memory>
#include <vector>

namespace
{
    struct Installation
    {
        std::shared_ptr<HeatingSourceFilter> filter = std::make_shared<HeatingSourceFilter>("heating");
        std::vector<std::shared_ptr<Pin>> valves;
        std::shared_ptr<Pin> boiler = PinFactory::CreateInputPin<DigitalValue>();
        std::shared_ptr<Pin> pump = PinFactory::CreateInputPin<DigitalValue>();

        explicit Installation(bool powerLost = true)
        {
            if (powerLost)
                filter->OnPowerLost(); // Starts with a cold boiler

            for (size_t i = 0; i < 4; i++)
            {
                valves.push_back(PinFactory::CreateOutputPin<DigitalValue>());
                Pin::Connect(filter->GetPin(PinDirection::Input, i), valves.back());
            }

            Pin::Connect(boiler, filter->GetPin(PinDirection::Output, 0));
            Pin::Connect(pump, filter->GetPin(PinDirection::Output, 1));
        }

        void Valve(size_t index, bool open) { valves[index]->SetState(DigitalValue(open)); }

        void WaitSeconds(int seconds) { Wait(seconds * 10); }

        void Wait(int hundredsOfMs)
        {
            for (int i = 0; i < hundredsOfMs; i++)
                filter->Every100Ms();
        }

        bool BoilerOn() const { return boiler->GetStateAs<DigitalValue>(); }
        bool PumpOn() const { return pump->GetStateAs<DigitalValue>(); }
    };
}

void setUp(void)
{
}

void tearDown(void)
{
}

void HeatingSourceFilter_NoDemand_EverythingOff()
{
    // Arrange
    Installation heating;

    // Act
    heating.WaitSeconds(600);

    // Assert
    TEST_ASSERT_FALSE(heating.BoilerOn());
    TEST_ASSERT_FALSE(heating.PumpOn());
}

void HeatingSourceFilter_Demand_StartsBoilerAndPumpAfterTheStartDelay()
{
    // Arrange
    Installation heating;

    // Act
    heating.Valve(2, true);
    heating.Wait(120 * 10 - 1);

    // Assert
    TEST_ASSERT_FALSE(heating.BoilerOn());
    TEST_ASSERT_FALSE(heating.PumpOn());

    heating.Wait(1);
    TEST_ASSERT_TRUE(heating.BoilerOn());
    TEST_ASSERT_TRUE(heating.PumpOn());
}

void HeatingSourceFilter_DemandEnds_StopsTheBoilerAndRunsThePumpOn()
{
    // Arrange
    Installation heating;
    heating.Valve(0, true);
    heating.WaitSeconds(120);
    TEST_ASSERT_TRUE(heating.BoilerOn());

    // Act
    heating.Valve(0, false);

    // Assert
    TEST_ASSERT_FALSE(heating.BoilerOn());
    TEST_ASSERT_TRUE(heating.PumpOn());

    heating.Wait(300 * 10 - 1);
    TEST_ASSERT_TRUE(heating.PumpOn());

    heating.Wait(1);
    TEST_ASSERT_FALSE(heating.PumpOn());
}

void HeatingSourceFilter_AnyOfTheValves_IsDemand()
{
    // Arrange
    Installation heating;
    heating.Valve(1, true);
    heating.Valve(3, true);
    heating.WaitSeconds(120);

    // Act
    heating.Valve(1, false);

    // Assert
    TEST_ASSERT_TRUE(heating.BoilerOn());
}

void HeatingSourceFilter_DemandGoneDuringTheStartDelay_StartsNothingAndStartsOver()
{
    // Arrange
    Installation heating;
    heating.Valve(0, true);
    heating.WaitSeconds(100);

    // Act
    heating.Valve(0, false);
    heating.WaitSeconds(30);
    heating.Valve(0, true);
    heating.WaitSeconds(100);

    // Assert
    TEST_ASSERT_FALSE(heating.BoilerOn());
    TEST_ASSERT_FALSE(heating.PumpOn());

    heating.WaitSeconds(20);
    TEST_ASSERT_TRUE(heating.BoilerOn());
}

void HeatingSourceFilter_DemandDuringTheOverrun_KeepsThePumpRunning()
{
    // Arrange
    Installation heating;
    heating.Valve(0, true);
    heating.WaitSeconds(120);
    heating.Valve(0, false);
    heating.WaitSeconds(60);

    // Act
    heating.Valve(1, true);
    heating.WaitSeconds(119);

    // Assert
    TEST_ASSERT_FALSE(heating.BoilerOn());
    TEST_ASSERT_TRUE(heating.PumpOn());

    heating.WaitSeconds(1);
    TEST_ASSERT_TRUE(heating.BoilerOn());
}

void HeatingSourceFilter_Settings_ChangeTheTimes()
{
    // Arrange
    Installation heating;
    TEST_ASSERT_TRUE(heating.filter->TryApplySettings("StartDelay:0,PumpOverrun:10"));

    // Act & Assert
    heating.Valve(0, true);
    TEST_ASSERT_TRUE(heating.BoilerOn());

    heating.Valve(0, false);
    heating.WaitSeconds(10);
    TEST_ASSERT_FALSE(heating.PumpOn());
}

void HeatingSourceFilter_Settings_AreWholeSecondsWithinLimits()
{
    // Arrange
    Installation heating;

    // Act & Assert
    TEST_ASSERT_FALSE(heating.filter->TryApplySettings("StartDelay:12.5"));
    TEST_ASSERT_FALSE(heating.filter->TryApplySettings("PumpOverrun:4000"));
    TEST_ASSERT_FALSE(heating.filter->TryApplySettings("StartDelay:-1"));
    TEST_ASSERT_EQUAL_STRING("StartDelay:120,PumpOverrun:300", heating.filter->FormatSettings().c_str());
}

// Commands of a relay module, for the relay with this index
static uint16_t RelayOn(int index) { return 0x01 | (index << 4); }
static uint16_t RelayOff(int index) { return 0x02 | (index << 4); }

static long CountSent(const MockBus& bus, uint16_t command)
{
    return std::count(bus.SentData.begin(), bus.SentData.end(), command);
}

void HeatingSourceFilter_Restart_StopsTheBoilerAndRunsThePumpOn()
{
    // Arrange: the boiler can still be on, or hot
    MockBus bus;
    bus.SucceedsWhenQueueIsEmpty = true;
    RelaisModule module(bus, 0x10, 8);
    Installation heating(false);
    TEST_ASSERT_TRUE(Pin::Connect(module.GetPin(PinDirection::Input, 0), heating.filter->GetPin(PinDirection::Output, 0)));
    TEST_ASSERT_TRUE(Pin::Connect(module.GetPin(PinDirection::Input, 1), heating.filter->GetPin(PinDirection::Output, 1)));

    // Act
    heating.Wait(1);
    module.Tick(0);
    module.Tick(0);
    heating.WaitSeconds(299);

    // Assert
    TEST_ASSERT_EQUAL(1, CountSent(bus, RelayOff(0)));
    TEST_ASSERT_EQUAL(0, CountSent(bus, RelayOn(0)));
    TEST_ASSERT_EQUAL(0, CountSent(bus, RelayOff(1)));
    TEST_ASSERT_TRUE(heating.PumpOn());

    heating.WaitSeconds(1);
    TEST_ASSERT_EQUAL(1, CountSent(bus, RelayOff(1)));
    TEST_ASSERT_FALSE(heating.PumpOn());
}

void HeatingSourceFilter_PowerLost_SwitchesBothOff()
{
    // Arrange
    MockBus bus;
    bus.SucceedsWhenQueueIsEmpty = true;
    RelaisModule module(bus, 0x10, 8);
    Installation heating;
    TEST_ASSERT_TRUE(Pin::Connect(module.GetPin(PinDirection::Input, 0), heating.filter->GetPin(PinDirection::Output, 0)));
    TEST_ASSERT_TRUE(Pin::Connect(module.GetPin(PinDirection::Input, 1), heating.filter->GetPin(PinDirection::Output, 1)));

    // Act
    heating.WaitSeconds(10);
    module.Tick(0);
    module.Tick(0);

    // Assert
    TEST_ASSERT_EQUAL(1, CountSent(bus, RelayOff(0)));
    TEST_ASSERT_EQUAL(1, CountSent(bus, RelayOff(1)));
    TEST_ASSERT_FALSE(heating.PumpOn());
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(HeatingSourceFilter_NoDemand_EverythingOff);
    RUN_TEST(HeatingSourceFilter_Demand_StartsBoilerAndPumpAfterTheStartDelay);
    RUN_TEST(HeatingSourceFilter_DemandEnds_StopsTheBoilerAndRunsThePumpOn);
    RUN_TEST(HeatingSourceFilter_AnyOfTheValves_IsDemand);
    RUN_TEST(HeatingSourceFilter_DemandGoneDuringTheStartDelay_StartsNothingAndStartsOver);
    RUN_TEST(HeatingSourceFilter_DemandDuringTheOverrun_KeepsThePumpRunning);
    RUN_TEST(HeatingSourceFilter_Settings_ChangeTheTimes);
    RUN_TEST(HeatingSourceFilter_Settings_AreWholeSecondsWithinLimits);
    RUN_TEST(HeatingSourceFilter_Restart_StopsTheBoilerAndRunsThePumpOn);
    RUN_TEST(HeatingSourceFilter_PowerLost_SwitchesBothOff);

    return UNITY_END();
}
