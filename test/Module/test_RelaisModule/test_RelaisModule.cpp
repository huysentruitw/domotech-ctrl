#include <unity.h>
#include <algorithm>
#include <memory>

#include <Modules/RelaisModule.h>
#include <PinFactory.h>
#include "../../Mocks/MockBus.h"

void setUp(void)
{
    // Setup for each test
}

void tearDown(void)
{
    // Cleanup after each test
}

void RelaisModule_CreateFromInitialData_InitializesCorrectly()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint16_t initialData = 0x0004; // 4 relais
    
    // Act
    auto module = RelaisModule::CreateFromInitialData(bus, address, initialData);
    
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

void RelaisModule_Process_InitialExchange_RequestFeedbackState()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint8_t numberOfRelais = 4;
    
    // Setup mock response for poll
    ScanResponse pollResponse =
    {
        .Success = true,
        .RespondedWithTypeAndData = false,
    };
    bus.QueueResponse(pollResponse);
    
    RelaisModule module(bus, address, numberOfRelais);
    
    // Act
    auto response = module.Process();
    
    // Assert
    TEST_ASSERT_TRUE(response.Success);
    TEST_ASSERT_TRUE(bus.ExchangeCalled);
    TEST_ASSERT_TRUE(bus.LastForceDataExchange);
    TEST_ASSERT_EQUAL(address, bus.LastExchangeAddress);
}

void RelaisModule_Process_SubsequentExchange_NoFeedbackStateChange()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint8_t numberOfRelais = 4;
    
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

    RelaisModule module(bus, address, numberOfRelais);
    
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

void RelaisModule_Process_SubsequentExchange_WithFeedbackStateChange()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint8_t numberOfRelais = 4;
    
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
        .Data = 0x0003 // First two relais are ON
    };
    bus.QueueResponse(initialResponse);
    bus.QueueResponse(subsequentResponse);

    RelaisModule module(bus, address, numberOfRelais);
    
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
    TEST_ASSERT_EQUAL(DigitalValue(true), module.GetPin(PinDirection::Output, 0).lock()->GetStateAs<DigitalValue>());  // First relais ON
    TEST_ASSERT_EQUAL(DigitalValue(true), module.GetPin(PinDirection::Output, 1).lock()->GetStateAs<DigitalValue>());  // Second relais ON
    TEST_ASSERT_EQUAL(DigitalValue(false), module.GetPin(PinDirection::Output, 2).lock()->GetStateAs<DigitalValue>()); // Third relais OFF
    TEST_ASSERT_EQUAL(DigitalValue(false), module.GetPin(PinDirection::Output, 3).lock()->GetStateAs<DigitalValue>()); // Fourth relais OFF
}

void RelaisModule_Process_FailedPoll()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint8_t numberOfRelais = 4;
    
    // Setup mock response for failed poll
    ScanResponse failedResponse =
    {
        .Success = false
    };
    bus.QueueResponse(failedResponse);
    
    RelaisModule module(bus, address, numberOfRelais);
    
    // Act
    auto response = module.Process();
    
    // Assert
    TEST_ASSERT_FALSE(response.Success);
    TEST_ASSERT_TRUE(bus.ExchangeCalled);
    TEST_ASSERT_TRUE(bus.LastForceDataExchange);
}

void RelaisModule_UpdateRelaisState()
{
    // Arrange
    MockBus bus;
    const uint8_t address = 0x20;
    const uint8_t numberOfRelais = 4;
    
    // Setup mock response for Exchange
    ScanResponse exchangeResponse =
    {
        .Success = true
    };
    bus.QueueResponse(exchangeResponse);
    
    RelaisModule module(bus, address, numberOfRelais);
    
    // Get input pin and set its state to trigger UpdateRelaisState
    module.GetPin(PinDirection::Input, 2).lock()->SetState(DigitalValue(true)); // Set third relais to ON
    
    // Assert
    TEST_ASSERT_TRUE(bus.ExchangeCalled);
    TEST_ASSERT_EQUAL(address, bus.LastExchangeAddress);
    TEST_ASSERT_EQUAL(0x21, bus.LastExchangeData); // CMD1 (0x01) | (relaisIndex(2) << 4) = 0x21
}

void RelaisModule_DestroyedThroughBasePointer_ReleasesPins()
{
    // Arrange
    MockBus bus;
    std::unique_ptr<Module> module = RelaisModule::CreateFromInitialData(bus, 0x20, 0x0004);
    std::weak_ptr<Pin> inputPin = module->GetPin(PinDirection::Input, 0);
    std::weak_ptr<Pin> outputPin = module->GetPin(PinDirection::Output, 0);

    // Act
    std::shared_ptr<Module> shared = std::move(module); // Same conversion as ModuleCollection
    shared.reset();

    // Assert
    TEST_ASSERT_TRUE(inputPin.expired());
    TEST_ASSERT_TRUE(outputPin.expired());
}

void RelaisModule_LostCommand_IsSentAgainAfterTheNextPoll()
{
    // Arrange
    MockBus bus;
    RelaisModule module(bus, 0x20, 4);
    module.GetPin(PinDirection::Input, 2).lock()->SetState(DigitalValue(true)); // No response queued: gets lost
    bus.QueueResponse({ .Success = true }); // Poll
    bus.QueueResponse({ .Success = true }); // Resent command

    // Act
    module.Tick(0);

    // Assert
    TEST_ASSERT_EQUAL(0x21, bus.LastExchangeData); // CMD1 (0x01) | (index(2) << 4)
    TEST_ASSERT_TRUE(bus.ResponseQueue.empty());

    // Act: confirmed now, so only polled from here on
    bus.QueueResponse({ .Success = true });
    module.Tick(0);

    // Assert
    TEST_ASSERT_EQUAL(0x06, bus.LastExchangeData);
}

void RelaisModule_LostCommand_IsSentAgainWithTheLatestState()
{
    // Arrange
    MockBus bus;
    RelaisModule module(bus, 0x20, 4);
    auto pin = module.GetPin(PinDirection::Input, 2).lock();
    pin->SetState(DigitalValue(true));  // Lost
    pin->SetState(DigitalValue(false)); // Lost
    bus.QueueResponse({ .Success = true }); // Poll
    bus.QueueResponse({ .Success = true }); // Resent command

    // Act
    module.Tick(0);

    // Assert
    TEST_ASSERT_EQUAL(0x22, bus.LastExchangeData); // CMD2 (0x02) | (index(2) << 4)
    TEST_ASSERT_TRUE(bus.ResponseQueue.empty());
}

void RelaisModule_LostCommand_IsNotSentWhileTheModuleIsAbsent()
{
    // Arrange
    MockBus bus;
    RelaisModule module(bus, 0x20, 4);
    module.GetPin(PinDirection::Input, 2).lock()->SetState(DigitalValue(true)); // Lost

    // Act
    module.Tick(0); // The poll fails too

    // Assert
    TEST_ASSERT_EQUAL(0x06, bus.LastExchangeData);
}

void RelaisModule_LostCommands_AreAllSentAgain()
{
    // Arrange
    MockBus bus;
    RelaisModule module(bus, 0x20, 4);
    module.GetPin(PinDirection::Input, 0).lock()->SetState(DigitalValue(true)); // Lost
    module.GetPin(PinDirection::Input, 3).lock()->SetState(DigitalValue(true)); // Lost
    bus.QueueResponse({ .Success = true }); // Poll
    bus.QueueResponse({ .Success = true }); // First resent command; the second one gets lost again
    module.Tick(0);
    bus.QueueResponse({ .Success = true }); // Poll
    bus.QueueResponse({ .Success = true }); // Second resent command

    // Act
    module.Tick(0);

    // Assert
    TEST_ASSERT_EQUAL(0x31, bus.LastExchangeData); // CMD1 (0x01) | (index(3) << 4)
    TEST_ASSERT_TRUE(bus.ResponseQueue.empty());
}

// A module with two outputs in use; nothing uses the others
struct ConnectedRelais
{
    static constexpr uint16_t Poll = 0x06;
    static constexpr uint16_t On(int index) { return 0x01 | (index << 4); }
    static constexpr uint16_t Off(int index) { return 0x02 | (index << 4); }

    MockBus Bus;
    RelaisModule Module { Bus, 0x20, 4 };
    std::shared_ptr<Pin> First = PinFactory::CreateOutputPin<DigitalValue>();
    std::shared_ptr<Pin> Second = PinFactory::CreateOutputPin<DigitalValue>();

    ConnectedRelais()
    {
        Bus.SucceedsWhenQueueIsEmpty = true;
        Pin::Connect(Module.GetPin(PinDirection::Input, 0), First);
        Pin::Connect(Module.GetPin(PinDirection::Input, 1), Second);
    }

    void AssertSent(const std::vector<uint16_t>& expected)
    {
        TEST_ASSERT_EQUAL(expected.size(), Bus.SentData.size());
        for (size_t i = 0; i < expected.size(); i++)
            TEST_ASSERT_EQUAL_HEX16(expected[i], Bus.SentData[i]);
        Bus.ClearCalls();
    }
};

void RelaisModule_Start_SendsTheConnectedOutputsOnceAtTheSecondPoll()
{
    // Arrange: the relais can still be in the state from before the restart
    ConnectedRelais relais;

    // Act & Assert
    relais.Module.Tick(0);
    relais.AssertSent({ relais.Poll });
    relais.Module.Tick(0);
    relais.AssertSent({ relais.Poll, relais.Off(0), relais.Off(1) });
    relais.Module.Tick(0);
    relais.AssertSent({ relais.Poll });
}

void RelaisModule_Start_NotAnsweringYet_SendsTheOutputsOnceItDoes()
{
    // Arrange
    ConnectedRelais relais;
    relais.Bus.SucceedsWhenQueueIsEmpty = false;
    for (auto i = 0; i < 10; i++)
        relais.Module.Tick(0);
    relais.Bus.ClearCalls();
    relais.Bus.SucceedsWhenQueueIsEmpty = true;

    // Act: it is polled less often now
    for (auto tick = 0; tick < 256; tick++)
        relais.Module.Tick(tick);

    // Assert
    const auto& sent = relais.Bus.SentData;
    TEST_ASSERT_EQUAL(1, std::count(sent.begin(), sent.end(), relais.Off(0)));
    TEST_ASSERT_EQUAL(1, std::count(sent.begin(), sent.end(), relais.Off(1)));
}

void RelaisModule_Start_SwitchedOnAtOnce_FirstSwitchesTheOtherOff()
{
    // Arrange
    ConnectedRelais relais;

    // Act: the second one can still be on
    relais.First->SetState(DigitalValue(true));

    // Assert
    relais.AssertSent({ });
    relais.Module.Tick(0);
    relais.AssertSent({ relais.Poll });
    relais.Module.Tick(0);
    relais.AssertSent({ relais.Poll, relais.Off(1), relais.On(0) });
}

void RelaisModule_LostOff_HoldsBackOnUntilItArrives()
{
    // Arrange
    ConnectedRelais relais;
    relais.Module.Tick(0);
    relais.Second->SetState(DigitalValue(true));
    relais.Module.Tick(0);
    relais.Bus.SucceedsWhenQueueIsEmpty = false;
    relais.Second->SetState(DigitalValue(false)); // Lost
    relais.Bus.SucceedsWhenQueueIsEmpty = true;
    relais.Bus.ClearCalls();

    // Act
    relais.First->SetState(DigitalValue(true));

    // Assert
    relais.AssertSent({ });
    relais.Module.Tick(0);
    relais.AssertSent({ relais.Poll, relais.Off(1), relais.On(0) });

    // Nothing waits any more
    relais.Second->SetState(DigitalValue(true));
    relais.AssertSent({ relais.On(1) });
}

void RelaisModule_LostOff_LostAgain_StillHoldsBackOn()
{
    // Arrange
    ConnectedRelais relais;
    relais.Module.Tick(0);
    relais.Module.Tick(0);
    relais.Second->SetState(DigitalValue(true));
    relais.Bus.SucceedsWhenQueueIsEmpty = false;
    relais.Second->SetState(DigitalValue(false)); // Lost
    relais.First->SetState(DigitalValue(true));
    relais.Bus.ClearCalls();

    // Act
    relais.Bus.QueueResponse({ .Success = true }); // Poll; the command gets lost again
    relais.Module.Tick(0);

    // Assert
    relais.AssertSent({ relais.Poll, relais.Off(1) });
}

int main()
{
    UNITY_BEGIN();
    
    RUN_TEST(RelaisModule_CreateFromInitialData_InitializesCorrectly);
    RUN_TEST(RelaisModule_Process_InitialExchange_RequestFeedbackState);
    RUN_TEST(RelaisModule_Process_SubsequentExchange_NoFeedbackStateChange);
    RUN_TEST(RelaisModule_Process_SubsequentExchange_WithFeedbackStateChange);
    RUN_TEST(RelaisModule_Process_FailedPoll);
    RUN_TEST(RelaisModule_UpdateRelaisState);
    RUN_TEST(RelaisModule_DestroyedThroughBasePointer_ReleasesPins);
    RUN_TEST(RelaisModule_LostCommand_IsSentAgainAfterTheNextPoll);
    RUN_TEST(RelaisModule_LostCommand_IsSentAgainWithTheLatestState);
    RUN_TEST(RelaisModule_LostCommand_IsNotSentWhileTheModuleIsAbsent);
    RUN_TEST(RelaisModule_LostCommands_AreAllSentAgain);
    RUN_TEST(RelaisModule_Start_SendsTheConnectedOutputsOnceAtTheSecondPoll);
    RUN_TEST(RelaisModule_Start_NotAnsweringYet_SendsTheOutputsOnceItDoes);
    RUN_TEST(RelaisModule_Start_SwitchedOnAtOnce_FirstSwitchesTheOtherOff);
    RUN_TEST(RelaisModule_LostOff_HoldsBackOnUntilItArrives);
    RUN_TEST(RelaisModule_LostOff_LostAgain_StillHoldsBackOn);
    
    return UNITY_END();
}
