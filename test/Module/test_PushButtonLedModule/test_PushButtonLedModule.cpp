#include <unity.h>
#include <memory>

#include <Modules/PushButtonLedModule.h>
#include "../../Mocks/MockBus.h"

void setUp(void)
{
    // Setup for each test
}

void tearDown(void)
{
    // Cleanup after each test
}

void PushButtonLedModule_CreateFromInitialData_InitializesCorrectly()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x10;
    const uint16_t initialData = 0x4000; // 4 buttons

    // Act
    auto module = PushButtonLedModule::CreateFromInitialData(bus, address, initialData);

    // Assert
    TEST_ASSERT_EQUAL(4, module->GetPinCount(PinDirection::Output));
    TEST_ASSERT_EQUAL(4, module->GetPinCount(PinDirection::Input));

    // All button pins start false
    for (size_t i = 0; i < module->GetPinCount(PinDirection::Output); i++)
    {
        auto pin = module->GetPin(PinDirection::Output, i).lock();
        TEST_ASSERT_NOT_NULL(pin.get());
        TEST_ASSERT_EQUAL(DigitalValue(false), pin->GetStateAs<DigitalValue>());
    }
}

void PushButtonLedModule_Process_NoButtonsPressed()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint8_t numButtons = 4;

    ScanResponse poll =
    {
        .Success = true,
        .RespondedWithTypeAndData = false
    };
    bus.QueueResponse(poll);

    PushButtonLedModule module(bus, address, numButtons);

    // Act
    auto r = module.Process();

    // Assert
    TEST_ASSERT_TRUE(r.Success);
    TEST_ASSERT_FALSE(r.BoostPriority);
    TEST_ASSERT_TRUE(bus.ExchangeCalled);
    TEST_ASSERT_FALSE(bus.LastForceDataExchange);
    TEST_ASSERT_EQUAL(address, bus.LastExchangeAddress);
}

void PushButtonLedModule_Process_ButtonsPressed()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint8_t numButtons = 4;

    // ButtonMasks4 = {0x08, 0x04, 0x02, 0x01}
    ScanResponse poll =
    {
        .Success = true,
        .RespondedWithTypeAndData = true,
        .Data = 0x0008 // button 0 pressed
    };
    bus.QueueResponse(poll);

    PushButtonLedModule module(bus, address, numButtons);

    // Act
    auto r = module.Process();

    // Assert
    TEST_ASSERT_TRUE(r.Success);
    TEST_ASSERT_TRUE(r.BoostPriority);

    TEST_ASSERT_EQUAL(DigitalValue(true), module.GetPin(PinDirection::Output, 0).lock()->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), module.GetPin(PinDirection::Output, 1).lock()->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), module.GetPin(PinDirection::Output, 2).lock()->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), module.GetPin(PinDirection::Output, 3).lock()->GetStateAs<DigitalValue>());
}

void PushButtonLedModule_Process_ButtonsReleased()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint8_t numButtons = 4;

    ScanResponse first =
    {
        .Success = true,
        .RespondedWithTypeAndData = true,
        .Data = 0x0008 // button 0 pressed
    };
    ScanResponse second{
        .Success = true,
        .RespondedWithTypeAndData = false
    };

    bus.QueueResponse(first);
    bus.QueueResponse(second);

    PushButtonLedModule module(bus, address, numButtons);

    // First: pressed
    auto r1 = module.Process();
    TEST_ASSERT_TRUE(r1.Success);
    TEST_ASSERT_TRUE(r1.BoostPriority);

    bus.ClearCalls();

    // Second: released
    auto r2 = module.Process();
    TEST_ASSERT_TRUE(r2.Success);
    TEST_ASSERT_FALSE(r2.BoostPriority);

    for (size_t i = 0; i < module.GetPinCount(PinDirection::Output); i++)
        TEST_ASSERT_EQUAL(DigitalValue(false), module.GetPin(PinDirection::Output, i).lock()->GetStateAs<DigitalValue>());
}

void PushButtonLedModule_Process_ButtonsPressedThenForcedExchange()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint8_t numButtons = 4;

    ScanResponse first =
    {
        .Success = true,
        .RespondedWithTypeAndData = true,
        .Data = 0x0008
    };
    ScanResponse second{
        .Success = true,
        .RespondedWithTypeAndData = true,
        .Data = 0x0008
    };

    bus.QueueResponse(first);
    bus.QueueResponse(second);

    PushButtonLedModule module(bus, address, numButtons);

    auto r1 = module.Process();
    TEST_ASSERT_TRUE(r1.Success);

    bus.ClearCalls();

    auto r2 = module.Process();

    TEST_ASSERT_TRUE(r2.Success);
    TEST_ASSERT_TRUE(r2.BoostPriority);
    TEST_ASSERT_TRUE(bus.ExchangeCalled);
    TEST_ASSERT_TRUE(bus.LastForceDataExchange);
    TEST_ASSERT_EQUAL(0x06, bus.LastExchangeData);
}

void PushButtonLedModule_Process_FailedPoll()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint8_t numButtons = 4;

    ScanResponse fail =
    {
        .Success = false
    };
    bus.QueueResponse(fail);

    PushButtonLedModule module(bus, address, numButtons);

    // Act
    auto r = module.Process();

    // Assert
    TEST_ASSERT_FALSE(r.Success);
    TEST_ASSERT_TRUE(bus.ExchangeCalled);
}

void PushButtonLedModule_UpdateLed_TurnOn()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint8_t numButtons = 4;

    PushButtonLedModule module(bus, address, numButtons);

    bus.ClearCalls();

    // Act — simulate LED input pin change
    auto ledPin = module.GetPin(PinDirection::Input, 0).lock();
    ledPin->SetState(DigitalValue(true));

    // Assert
    TEST_ASSERT_TRUE(bus.ExchangeCalled);
    TEST_ASSERT_TRUE(bus.LastForceDataExchange);
    TEST_ASSERT_EQUAL(0x81, bus.LastExchangeData); // CMD1 | (0x80 >> 0)
}

void PushButtonLedModule_UpdateLed_TurnOff()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint8_t numButtons = 4;

    PushButtonLedModule module(bus, address, numButtons);

    auto ledPin = module.GetPin(PinDirection::Input, 0).lock();
    ledPin->SetState(DigitalValue(true));
    bus.ClearCalls();
 
    // Act
    ledPin->SetState(DigitalValue(false));

    // Assert
    TEST_ASSERT_TRUE(bus.ExchangeCalled);
    TEST_ASSERT_TRUE(bus.LastForceDataExchange);
    TEST_ASSERT_EQUAL(0x82, bus.LastExchangeData); // CMD2 | (0x80 >> 0)
}

void PushButtonLedModule_LostLedCommand_IsSentAgainAfterTheNextPoll()
{
    // Arrange
    MockBus bus;
    PushButtonLedModule module(bus, 0x20, 4);
    module.GetPin(PinDirection::Input, 1).lock()->SetState(DigitalValue(true)); // Lost
    bus.QueueResponse({ .Success = true }); // Poll
    bus.QueueResponse({ .Success = true }); // Resent command

    // Act
    module.Process();

    // Assert
    TEST_ASSERT_EQUAL(0x41, bus.LastExchangeData); // CMD1 | (0x80 >> 1)
    TEST_ASSERT_TRUE(bus.ResponseQueue.empty());
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(PushButtonLedModule_CreateFromInitialData_InitializesCorrectly);
    RUN_TEST(PushButtonLedModule_Process_NoButtonsPressed);
    RUN_TEST(PushButtonLedModule_Process_ButtonsPressed);
    RUN_TEST(PushButtonLedModule_Process_ButtonsReleased);
    RUN_TEST(PushButtonLedModule_Process_ButtonsPressedThenForcedExchange);
    RUN_TEST(PushButtonLedModule_Process_FailedPoll);
    RUN_TEST(PushButtonLedModule_UpdateLed_TurnOn);
    RUN_TEST(PushButtonLedModule_UpdateLed_TurnOff);
    RUN_TEST(PushButtonLedModule_LostLedCommand_IsSentAgainAfterTheNextPoll);

    return UNITY_END();
}
