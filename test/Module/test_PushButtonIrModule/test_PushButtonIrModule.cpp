#include <unity.h>
#include <memory>

#include <ModuleFactory.h>
#include <Modules/PushButtonIrModule.h>
#include "../../Mocks/MockBus.h"

namespace
{
    constexpr uint8_t Address = 0x20;
    constexpr size_t NumberOfButtons = 6;
    constexpr uint16_t RequestStatus = 0x0000;
    constexpr uint16_t ClearIrCode = 0xFF1E;
    constexpr uint16_t IrCodeReceived = 0x1000;

    constexpr ScanResponse NothingChanged = { .Success = true };
    constexpr ScanResponse NoAnswer = { .Success = false };

    constexpr ScanResponse Status(uint16_t data)
    {
        return { .Success = true, .RespondedWithTypeAndData = true, .Data = data };
    }

    bool IsPressed(const Module& module, size_t index)
    {
        return module.GetPin(PinDirection::Output, index).lock()->GetStateAs<DigitalValue>();
    }

    void AssertNothingPressed(const Module& module)
    {
        for (size_t i = 0; i < NumberOfButtons; i++)
            TEST_ASSERT_FALSE(IsPressed(module, i));
    }
}

void setUp(void)
{
}

void tearDown(void)
{
}

void PushButtonIrModule_CreatedByFactory_AlwaysHasSixButtons()
{
    MockBus bus;

    // An IR code can be waiting during detection, in the bits where other modules report their number of buttons
    for (const uint16_t initialData : { 0x0000, 0x1000 })
    {
        // Act
        const auto module = ModuleFactory::CreateModule(bus, ModuleType::PushButtonWithIr, Address, initialData);

        // Assert
        TEST_ASSERT_NOT_NULL(module.get());
        TEST_ASSERT_TRUE(module->GetType() == ModuleType::PushButtonWithIr);
        TEST_ASSERT_EQUAL(NumberOfButtons, module->GetPinCount(PinDirection::Output));
        TEST_ASSERT_EQUAL(0, module->GetPinCount(PinDirection::Input));
        TEST_ASSERT_EQUAL_HEX16(0, module->GenerateInitialData());
        AssertNothingPressed(*module);
    }
}

void PushButtonIrModule_Process_NothingPressed_PollsWithTheStatusCommand()
{
    // Arrange
    MockBus bus;
    PushButtonIrModule module(bus, Address);
    bus.QueueResponse(NothingChanged);

    // Act
    const auto response = module.Process();

    // Assert
    TEST_ASSERT_TRUE(response.Success);
    TEST_ASSERT_FALSE(response.BoostPriority);
    TEST_ASSERT_EQUAL(Address, bus.LastExchangeAddress);
    TEST_ASSERT_FALSE(bus.LastForceDataExchange);
    TEST_ASSERT_EQUAL(1, bus.SentData.size());
    TEST_ASSERT_EQUAL_HEX16(RequestStatus, bus.SentData[0]);
    AssertNothingPressed(module);
}

void PushButtonIrModule_Process_ButtonPressed_SetsOnlyItsPin()
{
    constexpr uint16_t masks[NumberOfButtons] = { 0x10, 0x20, 0x08, 0x04, 0x02, 0x01 };

    for (size_t pressed = 0; pressed < NumberOfButtons; pressed++)
    {
        // Arrange
        MockBus bus;
        PushButtonIrModule module(bus, Address);
        const uint16_t repeated = (masks[pressed] & 0x0F) << 8; // The module sends the lowest four buttons twice
        bus.QueueResponse(Status(masks[pressed] | repeated));

        // Act
        const auto response = module.Process();

        // Assert
        TEST_ASSERT_TRUE(response.Success);
        TEST_ASSERT_TRUE(response.BoostPriority);
        for (size_t i = 0; i < NumberOfButtons; i++)
            TEST_ASSERT_EQUAL(i == pressed, IsPressed(module, i));
    }
}

void PushButtonIrModule_Process_ButtonHeldThenReleased()
{
    // Arrange
    MockBus bus;
    PushButtonIrModule module(bus, Address);
    bus.QueueResponse(Status(0x0010));
    bus.QueueResponse(Status(0x0010));
    bus.QueueResponse(Status(0x0000));
    module.Process();

    // Act & Assert: held
    TEST_ASSERT_TRUE(module.Process().BoostPriority);
    TEST_ASSERT_TRUE(bus.LastForceDataExchange);
    TEST_ASSERT_TRUE(IsPressed(module, 0));

    // Act & Assert: released
    TEST_ASSERT_FALSE(module.Process().BoostPriority);
    AssertNothingPressed(module);
}

void PushButtonIrModule_Process_FailedPoll_KeepsTheButtons()
{
    // Arrange
    MockBus bus;
    PushButtonIrModule module(bus, Address);
    bus.QueueResponse(Status(0x0010));
    bus.QueueResponse(NoAnswer);
    module.Process();

    // Act
    const auto response = module.Process();

    // Assert
    TEST_ASSERT_FALSE(response.Success);
    TEST_ASSERT_TRUE(IsPressed(module, 0));
}

void PushButtonIrModule_Process_IrCodeReceived_ClearsItWithoutPressingAButton()
{
    // Arrange
    MockBus bus;
    PushButtonIrModule module(bus, Address);
    bus.QueueResponse(Status(IrCodeReceived));
    bus.QueueResponse(Status(0));

    // Act
    const auto response = module.Process();

    // Assert
    TEST_ASSERT_TRUE(response.Success);
    TEST_ASSERT_FALSE(response.BoostPriority);
    TEST_ASSERT_EQUAL(2, bus.SentData.size());
    TEST_ASSERT_EQUAL_HEX16(ClearIrCode, bus.SentData[1]);
    TEST_ASSERT_TRUE(bus.LastForceDataExchange);
    AssertNothingPressed(module);
}

void PushButtonIrModule_Process_ClearingTheIrCodeFails_StillReportsTheButtonAndTriesAgain()
{
    // Arrange
    MockBus bus;
    PushButtonIrModule module(bus, Address);
    bus.QueueResponse(Status(IrCodeReceived | 0x0020));
    bus.QueueResponse(NoAnswer);
    bus.QueueResponse(Status(IrCodeReceived));
    bus.QueueResponse(Status(0));

    // Act & Assert
    TEST_ASSERT_TRUE(module.Process().Success);
    TEST_ASSERT_TRUE(IsPressed(module, 1));

    TEST_ASSERT_TRUE(module.Process().Success);
    TEST_ASSERT_EQUAL(4, bus.SentData.size());
    TEST_ASSERT_EQUAL_HEX16(ClearIrCode, bus.SentData[3]);
    AssertNothingPressed(module);
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(PushButtonIrModule_CreatedByFactory_AlwaysHasSixButtons);
    RUN_TEST(PushButtonIrModule_Process_NothingPressed_PollsWithTheStatusCommand);
    RUN_TEST(PushButtonIrModule_Process_ButtonPressed_SetsOnlyItsPin);
    RUN_TEST(PushButtonIrModule_Process_ButtonHeldThenReleased);
    RUN_TEST(PushButtonIrModule_Process_FailedPoll_KeepsTheButtons);
    RUN_TEST(PushButtonIrModule_Process_IrCodeReceived_ClearsItWithoutPressingAButton);
    RUN_TEST(PushButtonIrModule_Process_ClearingTheIrCodeFails_StillReportsTheButtonAndTriesAgain);

    return UNITY_END();
}
