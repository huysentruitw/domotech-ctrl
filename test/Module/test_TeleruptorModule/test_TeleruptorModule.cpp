#include <unity.h>
#include <memory>

#include <Modules/TeleruptorModule.h>
#include "../../Mocks/MockBus.h"

void setUp(void)
{
    // Setup for each test
}

void tearDown(void)
{
    // Cleanup after each test
}

void TeleruptorModule_CreateFromInitialData_InitializesCorrectly()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint16_t initialData = 0x0004; // 4 teleruptors
    
    // Act
    auto module = TeleruptorModule::CreateFromInitialData(bus, address, initialData);
    
    // Assert
    TEST_ASSERT_EQUAL(4, module->GetPinCount(PinDirection::Input));
    TEST_ASSERT_EQUAL(4, module->GetPinCount(PinDirection::Output));
    
    // Verify each input pin is initially set to false
    for (size_t i = 0; i < module->GetPinCount(PinDirection::Input); i++)
    {
        auto pin = module->GetPin(PinDirection::Input, i).lock();
        TEST_ASSERT_NOT_NULL(pin.get());
        TEST_ASSERT_EQUAL(DigitalValue(false), pin->GetStateAs<DigitalValue>());
    }
    
    // Verify each output pin is initially set to false
    for (size_t i = 0; i < module->GetPinCount(PinDirection::Output); i++)
    {
        auto pin = module->GetPin(PinDirection::Output, i).lock();
        TEST_ASSERT_NOT_NULL(pin.get());
        TEST_ASSERT_EQUAL(DigitalValue(false), pin->GetStateAs<DigitalValue>());
    }
}

void TeleruptorModule_Process_InitialExchange_RequestFeedbackState()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint16_t numberOfTeleruptors = 4;
    
    // Setup mock response for poll
    ScanResponse pollResponse =
    {
        .Success = true,
        .RespondedWithTypeAndData = false,
    };
    bus.QueueResponse(pollResponse);
    
    TeleruptorModule module(bus, address, numberOfTeleruptors);
    
    // Act
    auto response = module.Process();
    
    // Assert
    TEST_ASSERT_TRUE(response.Success);
    TEST_ASSERT_TRUE(bus.ExchangeCalled);
    TEST_ASSERT_TRUE(bus.LastForceDataExchange);
    TEST_ASSERT_EQUAL(address, bus.LastExchangeAddress);
}

void TeleruptorModule_Process_SubsequentExchange_NoFeedbackStateChange()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint16_t numberOfTeleruptors = 4;
    
    // Setup mock response for poll
    ScanResponse initialResponse =
    {
        .Success = true,
        .RespondedWithTypeAndData = true,
    };
    ScanResponse subsequentResponse =
    {
        .Success = true,
        .RespondedWithTypeAndData = false,
    };
    bus.QueueResponse(initialResponse);
    bus.QueueResponse(subsequentResponse);

    TeleruptorModule module(bus, address, numberOfTeleruptors);
    
    // Act
    module.Process();
    bus.ClearCalls(); // Ignore initial exchange
    auto response = module.Process();
    
    // Assert
    TEST_ASSERT_TRUE(response.Success);
    TEST_ASSERT_TRUE(bus.ExchangeCalled);
    TEST_ASSERT_FALSE(bus.LastForceDataExchange);
    TEST_ASSERT_EQUAL(address, bus.LastExchangeAddress);
}

void TeleruptorModule_Process_SubsequentExchange_WithFeedbackStateChange()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint16_t numberOfTeleruptors = 4;
    
    // Setup mock response for poll
    ScanResponse initialResponse =
    {
        .Success = true,
        .RespondedWithTypeAndData = true,
    };
    ScanResponse subsequentResponse =
    {
        .Success = true,
        .RespondedWithTypeAndData = true,
        .Data = 0x0003 // First two teleruptors are ON
    };
    bus.QueueResponse(initialResponse);
    bus.QueueResponse(subsequentResponse);

    TeleruptorModule module(bus, address, numberOfTeleruptors);
    
    // Act
    module.Process();
    bus.ClearCalls(); // Ignore initial exchange
    auto response = module.Process();
    
    // Assert
    TEST_ASSERT_TRUE(response.Success);
    TEST_ASSERT_TRUE(bus.ExchangeCalled);
    TEST_ASSERT_FALSE(bus.LastForceDataExchange);
    TEST_ASSERT_EQUAL(address, bus.LastExchangeAddress);

    // Verify feedback pins state
    TEST_ASSERT_EQUAL(DigitalValue(true), module.GetPin(PinDirection::Output, 0).lock()->GetStateAs<DigitalValue>());  // First teleruptor ON
    TEST_ASSERT_EQUAL(DigitalValue(true), module.GetPin(PinDirection::Output, 1).lock()->GetStateAs<DigitalValue>());  // Second teleruptor ON
    TEST_ASSERT_EQUAL(DigitalValue(false), module.GetPin(PinDirection::Output, 2).lock()->GetStateAs<DigitalValue>()); // Third teleruptor OFF
    TEST_ASSERT_EQUAL(DigitalValue(false), module.GetPin(PinDirection::Output, 3).lock()->GetStateAs<DigitalValue>()); // Fourth teleruptor OFF
}

void TeleruptorModule_Process_FailedPoll()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint16_t numberOfTeleruptors = 4;
    
    // Setup mock response for failed poll
    ScanResponse failedResponse =
    {
        .Success = false
    };
    bus.QueueResponse(failedResponse);
    
    TeleruptorModule module(bus, address, numberOfTeleruptors);
    
    // Act
    auto response = module.Process();
    
    // Assert
    TEST_ASSERT_FALSE(response.Success);
    TEST_ASSERT_TRUE(bus.ExchangeCalled);
    TEST_ASSERT_TRUE(bus.LastForceDataExchange);
}

void TeleruptorModule_UpdateTeleruptorState()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint16_t numberOfTeleruptors = 4;
    
    // Setup mock response for Exchange
    ScanResponse exchangeResponse =
    {
        .Success = true
    };
    bus.QueueResponse(exchangeResponse);
    
    TeleruptorModule module(bus, address, numberOfTeleruptors);
    
    // Get input pin and set its state to trigger UpdateTeleruptorState
    module.GetPin(PinDirection::Input, 2).lock()->SetState(DigitalValue(true)); // Set third teleruptor to ON
    
    // Assert
    TEST_ASSERT_TRUE(bus.ExchangeCalled);
    TEST_ASSERT_EQUAL(address, bus.LastExchangeAddress);
    TEST_ASSERT_EQUAL(0x21, bus.LastExchangeData); // CMD1 (0x01) | (teleruptorIndex(2) << 4) = 0x21
}

void TeleruptorModule_LostCommand_IsSentAgainAfterTheNextPoll()
{
    // Arrange
    MockBus bus;
    TeleruptorModule module(bus, 0x20, 4);
    module.GetPin(PinDirection::Input, 2).lock()->SetState(DigitalValue(true)); // No response queued: gets lost
    bus.QueueResponse({ .Success = true }); // Poll
    bus.QueueResponse({ .Success = true }); // Resent command

    // Act
    module.Process();

    // Assert
    TEST_ASSERT_EQUAL(0x21, bus.LastExchangeData); // CMD1 (0x01) | (index(2) << 4)
    TEST_ASSERT_TRUE(bus.ResponseQueue.empty());

    // Act: confirmed now, so only polled from here on
    bus.QueueResponse({ .Success = true });
    module.Process();

    // Assert
    TEST_ASSERT_EQUAL(0x06, bus.LastExchangeData);
}

void TeleruptorModule_LostCommand_IsSentAgainWithTheLatestState()
{
    // Arrange
    MockBus bus;
    TeleruptorModule module(bus, 0x20, 4);
    auto pin = module.GetPin(PinDirection::Input, 2).lock();
    pin->SetState(DigitalValue(true));  // Lost
    pin->SetState(DigitalValue(false)); // Lost
    bus.QueueResponse({ .Success = true }); // Poll
    bus.QueueResponse({ .Success = true }); // Resent command

    // Act
    module.Process();

    // Assert
    TEST_ASSERT_EQUAL(0x22, bus.LastExchangeData); // CMD2 (0x02) | (index(2) << 4)
    TEST_ASSERT_TRUE(bus.ResponseQueue.empty());
}

void TeleruptorModule_LostCommand_IsNotSentWhileTheModuleIsAbsent()
{
    // Arrange
    MockBus bus;
    TeleruptorModule module(bus, 0x20, 4);
    module.GetPin(PinDirection::Input, 2).lock()->SetState(DigitalValue(true)); // Lost

    // Act
    module.Process(); // The poll fails too

    // Assert
    TEST_ASSERT_EQUAL(0x06, bus.LastExchangeData);
}

void TeleruptorModule_LostCommands_AreAllSentAgain()
{
    // Arrange
    MockBus bus;
    TeleruptorModule module(bus, 0x20, 4);
    module.GetPin(PinDirection::Input, 0).lock()->SetState(DigitalValue(true)); // Lost
    module.GetPin(PinDirection::Input, 3).lock()->SetState(DigitalValue(true)); // Lost
    bus.QueueResponse({ .Success = true }); // Poll
    bus.QueueResponse({ .Success = true }); // First resent command; the second one gets lost again
    module.Process();
    bus.QueueResponse({ .Success = true }); // Poll
    bus.QueueResponse({ .Success = true }); // Second resent command

    // Act
    module.Process();

    // Assert
    TEST_ASSERT_EQUAL(0x31, bus.LastExchangeData); // CMD1 (0x01) | (index(3) << 4)
    TEST_ASSERT_TRUE(bus.ResponseQueue.empty());
}

int main()
{
    UNITY_BEGIN();
    
    RUN_TEST(TeleruptorModule_CreateFromInitialData_InitializesCorrectly);
    RUN_TEST(TeleruptorModule_Process_InitialExchange_RequestFeedbackState);
    RUN_TEST(TeleruptorModule_Process_SubsequentExchange_NoFeedbackStateChange);
    RUN_TEST(TeleruptorModule_Process_SubsequentExchange_WithFeedbackStateChange);
    RUN_TEST(TeleruptorModule_Process_FailedPoll);
    RUN_TEST(TeleruptorModule_UpdateTeleruptorState);
    RUN_TEST(TeleruptorModule_LostCommand_IsSentAgainAfterTheNextPoll);
    RUN_TEST(TeleruptorModule_LostCommand_IsSentAgainWithTheLatestState);
    RUN_TEST(TeleruptorModule_LostCommand_IsNotSentWhileTheModuleIsAbsent);
    RUN_TEST(TeleruptorModule_LostCommands_AreAllSentAgain);
    
    return UNITY_END();
}
