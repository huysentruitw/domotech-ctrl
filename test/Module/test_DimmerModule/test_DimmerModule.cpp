#include <unity.h>
#include <memory>

#include <Modules/DimmerModule.h>
#include <DimmerControlValue.h>
#include "../../Mocks/MockBus.h"

void setUp(void)
{
    // Setup for each test
}

void tearDown(void)
{
    // Cleanup after each test
}

void DimmerModule_CreateFromInitialData_InitializesCorrectly()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x10;
    const uint16_t initialData = 0;
    
    // Act
    auto module = DimmerModule::CreateFromInitialData(bus, address, initialData);
    
    // Assert
    TEST_ASSERT_EQUAL(ModuleType::Dimmer, module->GetType());
    TEST_ASSERT_EQUAL(address, module->GetAddress());
    
    TEST_ASSERT_EQUAL(16, module->GetPinCount(PinDirection::Input));
    
    // Verify each pin is initially set to 0% with 0 fade time
    for (size_t i = 0; i < module->GetPinCount(PinDirection::Input); i++)
    {
        auto pin = module->GetPin(PinDirection::Input, i).lock();
        TEST_ASSERT_NOT_NULL(pin.get());
        TEST_ASSERT_EQUAL(0, pin->GetStateAs<DimmerControlValue>().GetPercentage());
        TEST_ASSERT_EQUAL(0, pin->GetStateAs<DimmerControlValue>().GetFadeTimeInSeconds());
    }
}

void DimmerModule_Process_SuccessfulPoll()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x10;
    const uint8_t numberOfChannels = 12; 
    
    // Setup mock responses
    ScanResponse pollResponse =
    {
        .Success = true,
        .RespondedWithTypeAndData = false
    };
    bus.QueueResponse(pollResponse);
    
    DimmerModule module(bus, address, numberOfChannels);
    
    // Act
    auto response = module.Process();
    
    // Assert
    TEST_ASSERT_TRUE(response.Success);
    TEST_ASSERT_FALSE(response.BoostPriority);
    TEST_ASSERT_TRUE(bus.ExchangeCalled);
    TEST_ASSERT_FALSE(bus.LastForceDataExchange);
    TEST_ASSERT_EQUAL(address, bus.LastExchangeAddress);
}

void DimmerModule_Process_FailedPoll()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x10;
    const uint8_t numberOfChannels = 12;
    
    // Setup mock responses with a failed poll
    ScanResponse pollResponse =
    {
        .Success = false
    };
    bus.QueueResponse(pollResponse);
    
    DimmerModule module(bus, address, numberOfChannels);
    
    // Act
    auto response = module.Process();
    
    // Assert
    TEST_ASSERT_FALSE(response.Success);
    TEST_ASSERT_TRUE(bus.ExchangeCalled);
    TEST_ASSERT_FALSE(bus.LastForceDataExchange);
    TEST_ASSERT_EQUAL(address, bus.LastExchangeAddress);
}

void DimmerModule_UpdateChannel_SendsCorrectCommands()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x10;
    const uint8_t numberOfChannels = 12;
    
    // Setup mock responses for the two Exchange calls
    ScanResponse response1 =
    {
        .Success = true
    };
    ScanResponse response2 =
    {
        .Success = true
    };
    bus.QueueResponse(response1);
    bus.QueueResponse(response2);
    
    DimmerModule module(bus, address, numberOfChannels);
    
    // Get a handle to the first dimmer channel pin
    auto pin = module.GetPin(PinDirection::Input, 0).lock();
    
    // Act - set the dimmer to 75% with a fade time of 5 seconds
    DimmerControlValue value(75, 5);
    pin->SetState(value);
    
    // Assert
    TEST_ASSERT_TRUE(bus.ExchangeCalled);
    TEST_ASSERT_EQUAL(address, bus.LastExchangeAddress);
    
    // The last exchange should have been for setting the percentage (CMD1 = 0x01)
    // with channel 1 (index 0 + 1) << 4 = 0x10 and 75% << 8 = 0x4B00
    TEST_ASSERT_EQUAL(0x01 | (75 << 8) | (1 << 4), bus.LastExchangeData);
}

void DimmerModule_UpdateMultipleChannels_SendsCorrectCommands()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x10;
    const uint8_t numberOfChannels = 12;
    
    // Setup mock responses for the Exchange calls (4 calls for 2 channels)
    for (int i = 0; i < 4; i++)
    {
        bus.QueueResponse({ .Success = true });
    }
    
    DimmerModule module(bus, address, numberOfChannels);
    
    // Get handles to multiple dimmer channel pins
    auto pin0 = module.GetPin(PinDirection::Input, 0).lock();
    auto pin5 = module.GetPin(PinDirection::Input, 5).lock();
    
    // Clear mock bus call flags
    bus.ClearCalls();
    
    // Act - set the dimmers to different values
    pin0->SetState(DimmerControlValue(50, 2)); // 50% with 2 seconds fade
    pin5->SetState(DimmerControlValue(100, 10)); // 100% with 10 seconds fade
    
    // Assert - Check that the correct commands were sent for both channels
    TEST_ASSERT_TRUE(bus.ExchangeCalled);
    TEST_ASSERT_EQUAL(address, bus.LastExchangeAddress);
    
    // The last exchange should have been for setting the percentage for channel 6 (index 5 + 1)
    TEST_ASSERT_EQUAL(0x01 | (100 << 8) | (6 << 4), bus.LastExchangeData);
}

void DimmerModule_LostPercentage_IsSentAgainAfterTheNextPoll()
{
    // Arrange
    MockBus bus;
    DimmerModule module(bus, 0x10, 16);
    bus.QueueResponse({ .Success = true }); // Fade time; the percentage gets lost
    module.GetPin(PinDirection::Input, 14).lock()->SetState(DimmerControlValue(75, 5));
    bus.QueueResponse({ .Success = true }); // Poll
    bus.QueueResponse({ .Success = true }); // Resent fade time
    bus.QueueResponse({ .Success = true }); // Resent percentage

    // Act
    module.Process();

    // Assert
    TEST_ASSERT_EQUAL(0x01 | (75 << 8) | (15 << 4), bus.LastExchangeData);
    TEST_ASSERT_TRUE(bus.ResponseQueue.empty());
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    
    RUN_TEST(DimmerModule_CreateFromInitialData_InitializesCorrectly);
    RUN_TEST(DimmerModule_Process_SuccessfulPoll);
    RUN_TEST(DimmerModule_Process_FailedPoll);
    RUN_TEST(DimmerModule_UpdateChannel_SendsCorrectCommands);
    RUN_TEST(DimmerModule_UpdateMultipleChannels_SendsCorrectCommands);
    RUN_TEST(DimmerModule_LostPercentage_IsSentAgainAfterTheNextPoll);
    
    return UNITY_END();
}
