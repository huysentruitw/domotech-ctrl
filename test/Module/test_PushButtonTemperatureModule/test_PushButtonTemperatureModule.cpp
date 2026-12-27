#include <unity.h>
#include <memory>

#include <Filters/ClimateFilter.h>
#include <Modules/PushButtonTemperatureModule.h>
#include "../../Mocks/MockBus.h"

namespace
{
    constexpr uint8_t NumberOfButtons = 6;
    constexpr ScanResponse NoButtonsPressed = { .Success = true, .RespondedWithTypeAndData = true, .Data = 0 };
    constexpr ScanResponse NothingChanged = { .Success = true };
    constexpr ScanResponse NoAnswer = { .Success = false };

    constexpr ScanResponse Measured(uint16_t halfDegrees)
    {
        return { .Success = true, .RespondedWithTypeAndData = true, .Data = halfDegrees };
    }

    // Every exchange fails, as the mock has no responses queued
    void StopAnswering(Module& module)
    {
        for (uint16_t tick = 0; tick < 1024; tick++)
            module.Tick(tick);
    }
}

void setUp(void)
{
    // Setup for each test
}

void tearDown(void)
{
    // Cleanup after each test
}

void PushButtonTemperatureModule_CreateFromInitialData_InitializesCorrectly()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x10;
    const uint16_t initialData = 0x6000; // 6 buttons

    // Act
    auto module = PushButtonTemperatureModule::CreateFromInitialData(bus, address, initialData);

    // Assert
    TEST_ASSERT_EQUAL(7, module->GetPinCount(PinDirection::Output)); // 6 buttons + 1 temperature pin

    // First 6 pins = buttons, last = temperature
    for (size_t i = 0; i < 6; i++)
    {
        auto pin = module->GetPin(PinDirection::Output, i).lock();
        TEST_ASSERT_NOT_NULL(pin.get());
        TEST_ASSERT_EQUAL(DigitalValue(false), pin->GetStateAs<DigitalValue>());
    }

    auto tempPin = module->GetPin(PinDirection::Output, 6).lock();
    TEST_ASSERT_NOT_NULL(tempPin.get());
    TEST_ASSERT_EQUAL((float)TemperatureValue(0), (float)tempPin->GetStateAs<TemperatureValue>());
}

void PushButtonTemperatureModule_Process_SuccessfulPoll_NoButtonsPressed()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint8_t numButtons = 6;

    ScanResponse pollResponse =
    {
        .Success = true,
        .RespondedWithTypeAndData = false,
    };
    bus.QueueResponse(pollResponse);

    PushButtonTemperatureModule module(bus, address, numButtons);

    // Act
    auto response = module.Process();

    // Assert
    TEST_ASSERT_TRUE(response.Success);
    TEST_ASSERT_FALSE(response.BoostPriority);
    TEST_ASSERT_TRUE(bus.ExchangeCalled);
    TEST_ASSERT_TRUE(bus.LastForceDataExchange);
    TEST_ASSERT_EQUAL(address, bus.LastExchangeAddress);
}

void PushButtonTemperatureModule_Process_SuccessfulPoll_ButtonsPressed()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint8_t numButtons = 6;

    // ButtonMasks6[0] = 0x10
    ScanResponse pollResponse =
    {
        .Success = true,
        .RespondedWithTypeAndData = true,
        .Data = 0x0010
    };
    bus.QueueResponse(pollResponse);

    PushButtonTemperatureModule module(bus, address, numButtons);

    // Act
    auto response = module.Process();

    // Assert
    TEST_ASSERT_TRUE(response.Success);
    TEST_ASSERT_TRUE(response.BoostPriority);

    TEST_ASSERT_EQUAL(DigitalValue(true), module.GetPin(PinDirection::Output, 0).lock()->GetStateAs<DigitalValue>());
    for (size_t i = 1; i < numButtons; i++)
        TEST_ASSERT_EQUAL(DigitalValue(false), module.GetPin(PinDirection::Output, i).lock()->GetStateAs<DigitalValue>());
}

void PushButtonTemperatureModule_Process_ButtonsReleased()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint8_t numButtons = 6;

    ScanResponse buttonsPressedResponse =
    {
        .Success = true,
        .RespondedWithTypeAndData = true,
        .Data = 0x0010,
    };
    ScanResponse temperatureResponse =
    {
        .Success = true,
        .RespondedWithTypeAndData = true,
        .Data = 0x0015,
    };
    ScanResponse buttonsReleasedResponse =
    {
        .Success = true,
        .RespondedWithTypeAndData = true,
        .Data = 0,
    };

    bus.QueueResponse(buttonsPressedResponse);
    bus.QueueResponse(temperatureResponse);
    bus.QueueResponse(buttonsReleasedResponse);

    PushButtonTemperatureModule module(bus, address, numButtons);

    // First process: button pressed
    auto r1 = module.Process();
    TEST_ASSERT_TRUE(r1.Success);
    TEST_ASSERT_TRUE(r1.BoostPriority);

    bus.ClearCalls();

    // Second process: released
    auto r2 = module.Process();
    TEST_ASSERT_TRUE(r2.Success);
    TEST_ASSERT_FALSE(r2.BoostPriority);

    for (size_t i = 0; i < numButtons; i++)
        TEST_ASSERT_EQUAL(DigitalValue(false), module.GetPin(PinDirection::Output, i).lock()->GetStateAs<DigitalValue>());
}

void PushButtonTemperatureModule_Process_FailedPoll()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint8_t numButtons = 6;

    ScanResponse fail =
    {
        .Success = false
    };
    bus.QueueResponse(fail);

    PushButtonTemperatureModule module(bus, address, numButtons);

    // Act
    auto response = module.Process();

    // Assert
    TEST_ASSERT_FALSE(response.Success);
    TEST_ASSERT_TRUE(bus.ExchangeCalled);
}

void PushButtonTemperatureModule_Process_TemperatureRequested()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint8_t numButtons = 6;

    // First: button state response (no buttons pressed)
    ScanResponse poll =
    {
        .Success = true,
        .RespondedWithTypeAndData = true,
        .Data = 0x0000
    };

    // Second: temperature response
    ScanResponse temp =
    {
        .Success = true,
        .RespondedWithTypeAndData = true,
        .Data = 0x000A // raw = 10 → 10 * 0.5 = 5.0°C
    };

    bus.QueueResponse(poll);
    bus.QueueResponse(temp);

    PushButtonTemperatureModule module(bus, address, numButtons);

    // Act
    auto r = module.Process();

    // Assert
    TEST_ASSERT_TRUE(r.Success);
    TEST_ASSERT_FALSE(r.BoostPriority);

    auto tempPin = module.GetPin(PinDirection::Output, numButtons).lock();
    TEST_ASSERT_EQUAL((float)TemperatureValue(5.0f), (float)tempPin->GetStateAs<TemperatureValue>());
}

void PushButtonTemperatureModule_StopsAnswering_ClosesTheValveOfAThermostat()
{
    // Arrange
    MockBus bus;
    PushButtonTemperatureModule module(bus, 0x20, NumberOfButtons);
    ClimateFilter thermostat;
    Pin::Connect(thermostat.GetPin(PinDirection::Input, 0), module.GetPin(PinDirection::Output, NumberOfButtons));

    bus.QueueResponse(NoButtonsPressed);
    bus.QueueResponse(Measured(36)); // 18 degrees
    module.Process();
    TEST_ASSERT_TRUE(thermostat.IsHeating());

    // Act
    StopAnswering(module);
    for (int i = 0; i < ClimateFilter::MinimumSwitchIntervalIn100Ms; i++)
        thermostat.Every100Ms();

    // Assert
    TEST_ASSERT_FALSE(thermostat.IsHeating());
    TEST_ASSERT_FALSE(thermostat.GetCurrentTemperature().has_value());
}

void PushButtonTemperatureModule_AnswersAgain_ReportsAnUnchangedTemperature()
{
    // Arrange
    MockBus bus;
    PushButtonTemperatureModule module(bus, 0x20, NumberOfButtons);
    const auto temperaturePin = module.GetPin(PinDirection::Output, NumberOfButtons).lock();

    bus.QueueResponse(NoButtonsPressed);
    bus.QueueResponse(Measured(36));
    module.Process();
    StopAnswering(module);
    TEST_ASSERT_FALSE(temperaturePin->GetStateAs<TemperatureValue>().IsKnown());

    // Act
    bus.QueueResponse(NoButtonsPressed);
    bus.QueueResponse(Measured(36));
    module.Process();

    // Assert
    TEST_ASSERT_TRUE(bus.LastForceDataExchange);
    TEST_ASSERT_TRUE(temperaturePin->GetStateAs<TemperatureValue>().IsKnown());
    TEST_ASSERT_EQUAL_FLOAT(18.0f, (float)temperaturePin->GetStateAs<TemperatureValue>());
}

void PushButtonTemperatureModule_FirstTemperatureRequestFails_AsksAgain()
{
    // Arrange
    MockBus bus;
    PushButtonTemperatureModule module(bus, 0x20, NumberOfButtons);
    const auto temperaturePin = module.GetPin(PinDirection::Output, NumberOfButtons).lock();

    bus.QueueResponse(NoButtonsPressed);
    bus.QueueResponse(NoAnswer);
    module.Process();
    TEST_ASSERT_FALSE(temperaturePin->GetStateAs<TemperatureValue>().IsKnown());

    // Act
    bus.QueueResponse(NoButtonsPressed);
    bus.QueueResponse(Measured(36));
    module.Process();

    // Assert
    TEST_ASSERT_EQUAL_FLOAT(18.0f, (float)temperaturePin->GetStateAs<TemperatureValue>());
}

void PushButtonTemperatureModule_MissesASinglePoll_KeepsTheTemperature()
{
    // Arrange
    MockBus bus;
    PushButtonTemperatureModule module(bus, 0x20, NumberOfButtons);
    const auto temperaturePin = module.GetPin(PinDirection::Output, NumberOfButtons).lock();

    bus.QueueResponse(NoButtonsPressed);
    bus.QueueResponse(Measured(36));
    bus.QueueResponse(NoAnswer);
    bus.QueueResponse(NothingChanged);

    // Act
    for (uint16_t tick = 0; !bus.ResponseQueue.empty(); tick++)
        module.Tick(tick);

    // Assert
    TEST_ASSERT_TRUE(module.IsAnswering());
    TEST_ASSERT_TRUE(temperaturePin->GetStateAs<TemperatureValue>().IsKnown());
}

void PushButtonTemperatureModule_TemperatureOffset_CorrectsReadings()
{
    // Arrange
    MockBus bus;
    PushButtonTemperatureModule module(bus, 0x20, NumberOfButtons);
    const auto temperaturePin = module.GetPin(PinDirection::Output, NumberOfButtons).lock();

    // Act: nothing measured yet, so there is nothing to correct
    TEST_ASSERT_TRUE(module.TryApplySettings("TemperatureOffset:-1.5"));

    // Assert
    TEST_ASSERT_FALSE(temperaturePin->GetStateAs<TemperatureValue>().IsKnown());

    // Act
    bus.QueueResponse(NoButtonsPressed);
    bus.QueueResponse(Measured(42)); // 21 degrees
    module.Process();

    // Assert
    TEST_ASSERT_EQUAL_FLOAT(19.5f, (float)temperaturePin->GetStateAs<TemperatureValue>());
}

void PushButtonTemperatureModule_TemperatureOffsetChanges_CorrectsTheLastReading()
{
    // Arrange
    MockBus bus;
    PushButtonTemperatureModule module(bus, 0x20, NumberOfButtons);
    ClimateFilter thermostat;
    Pin::Connect(thermostat.GetPin(PinDirection::Input, 0), module.GetPin(PinDirection::Output, NumberOfButtons));

    bus.QueueResponse(NoButtonsPressed);
    bus.QueueResponse(Measured(42)); // 21 degrees
    module.Process();
    TEST_ASSERT_EQUAL_FLOAT(21.0f, *thermostat.GetCurrentTemperature());
    TEST_ASSERT_FALSE(thermostat.IsHeating());

    // Act & Assert: without a new reading, and always from the measured temperature
    TEST_ASSERT_TRUE(module.TryApplySettings("TemperatureOffset:-1.5"));
    TEST_ASSERT_EQUAL_FLOAT(19.5f, *thermostat.GetCurrentTemperature());
    TEST_ASSERT_TRUE(thermostat.IsHeating());

    TEST_ASSERT_TRUE(module.TryApplySettings("TemperatureOffset:1"));
    TEST_ASSERT_EQUAL_FLOAT(22.0f, *thermostat.GetCurrentTemperature());
}

void PushButtonTemperatureModule_TemperatureOffset_StaysUnknownWhenNotAnswering()
{
    // Arrange
    MockBus bus;
    PushButtonTemperatureModule module(bus, 0x20, NumberOfButtons);
    const auto temperaturePin = module.GetPin(PinDirection::Output, NumberOfButtons).lock();

    bus.QueueResponse(NoButtonsPressed);
    bus.QueueResponse(Measured(42));
    module.Process();
    StopAnswering(module);

    // Act
    module.TryApplySettings("TemperatureOffset:2");

    // Assert
    TEST_ASSERT_FALSE(temperaturePin->GetStateAs<TemperatureValue>().IsKnown());
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(PushButtonTemperatureModule_CreateFromInitialData_InitializesCorrectly);
    RUN_TEST(PushButtonTemperatureModule_Process_SuccessfulPoll_NoButtonsPressed);
    RUN_TEST(PushButtonTemperatureModule_Process_SuccessfulPoll_ButtonsPressed);
    RUN_TEST(PushButtonTemperatureModule_Process_ButtonsReleased);
    RUN_TEST(PushButtonTemperatureModule_Process_FailedPoll);
    RUN_TEST(PushButtonTemperatureModule_Process_TemperatureRequested);
    RUN_TEST(PushButtonTemperatureModule_StopsAnswering_ClosesTheValveOfAThermostat);
    RUN_TEST(PushButtonTemperatureModule_AnswersAgain_ReportsAnUnchangedTemperature);
    RUN_TEST(PushButtonTemperatureModule_FirstTemperatureRequestFails_AsksAgain);
    RUN_TEST(PushButtonTemperatureModule_MissesASinglePoll_KeepsTheTemperature);
    RUN_TEST(PushButtonTemperatureModule_TemperatureOffset_CorrectsReadings);
    RUN_TEST(PushButtonTemperatureModule_TemperatureOffsetChanges_CorrectsTheLastReading);
    RUN_TEST(PushButtonTemperatureModule_TemperatureOffset_StaysUnknownWhenNotAnswering);

    return UNITY_END();
}
