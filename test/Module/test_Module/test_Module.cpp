#include <unity.h>

#include <ModuleFactory.h>
#include "../../Mocks/MockBus.h"

#include <vector>

namespace
{
    constexpr uint8_t Address = 11;
    constexpr uint16_t InitialData = 0x8008; // 8 buttons or inputs in the top 4 bits, 8 outputs in the lowest 4

    int CountPolls(ModuleType type, uint16_t ticks) noexcept
    {
        MockBus bus;
        bus.SucceedsWhenQueueIsEmpty = true;
        const auto module = ModuleFactory::CreateModule(bus, type, Address, InitialData);

        int polls = 0;
        for (uint16_t tick = 0; tick < ticks; tick++)
        {
            bus.ClearCalls();
            module->Tick(tick);
            polls += bus.ExchangeCalled ? 1 : 0;
        }

        return polls;
    }
}

void setUp(void)
{
}

void tearDown(void)
{
}

void Module_Tick_PollsButtonsAndInputsEveryFourTicks()
{
    TEST_ASSERT_EQUAL(16, CountPolls(ModuleType::PushButton, 64));
    TEST_ASSERT_EQUAL(16, CountPolls(ModuleType::PushButtonWithLed, 64));
    TEST_ASSERT_EQUAL(16, CountPolls(ModuleType::PushButtonWithTemperature, 64));
    TEST_ASSERT_EQUAL(16, CountPolls(ModuleType::PushButtonWithIr, 64));
    TEST_ASSERT_EQUAL(16, CountPolls(ModuleType::Input, 64));
}

void Module_Tick_PollsOtherModulesEveryEightTicks()
{
    TEST_ASSERT_EQUAL(8, CountPolls(ModuleType::Dimmer, 64));
    TEST_ASSERT_EQUAL(8, CountPolls(ModuleType::Relais, 64));
    TEST_ASSERT_EQUAL(8, CountPolls(ModuleType::Teleruptor, 64));
}

void Module_Tick_ReturnsToItsOwnPriorityAfterAFailedPoll()
{
    // Arrange
    MockBus bus;
    bus.SucceedsWhenQueueIsEmpty = true;
    bus.QueueResponse({ .Success = false });
    const auto module = ModuleFactory::CreateModule(bus, ModuleType::PushButton, Address, InitialData);

    // Act
    std::vector<uint16_t> polledAt;
    for (uint16_t tick = 0; tick < 24; tick++)
    {
        bus.ClearCalls();
        module->Tick(tick);
        if (bus.ExchangeCalled)
            polledAt.push_back(tick + Address);
    }

    // Assert: the poll at 12 fails, so the next one waits for a multiple of 8
    const std::vector<uint16_t> expected = { 12, 16, 20, 24, 28, 32 };
    TEST_ASSERT_TRUE(polledAt == expected);
}

void Module_TakeScanCounters_CountsPollsAndRetriesSinceThePreviousCall()
{
    // Arrange
    MockBus bus;
    bus.SucceedsWhenQueueIsEmpty = true;
    bus.QueueResponse({ .Success = true, .Retries = 2 });
    const auto module = ModuleFactory::CreateModule(bus, ModuleType::Relais, Address, InitialData);

    // Act
    for (uint16_t tick = 0; tick < 16; tick++)
        module->Tick(tick);
    const auto counters = module->TakeScanCounters();
    const auto countersAfterwards = module->TakeScanCounters();

    // Assert
    TEST_ASSERT_EQUAL(2, counters.Scans);
    TEST_ASSERT_EQUAL(2, counters.Retries);
    TEST_ASSERT_EQUAL(0, counters.Failures);
    TEST_ASSERT_EQUAL(0, countersAfterwards.Scans);
    TEST_ASSERT_EQUAL(0, countersAfterwards.Retries);
}

void Module_TakeScanCounters_LeavesOutFailuresOnceKnownNotToAnswer()
{
    // Arrange
    MockBus bus; // Never answers
    const auto module = ModuleFactory::CreateModule(bus, ModuleType::Relais, Address, InitialData);

    // Act
    uint16_t tick = 0;
    while (module->IsAnswering())
        module->Tick(tick++);
    const auto whileStopping = module->TakeScanCounters();
    for (int i = 0; i < 1024; i++)
        module->Tick(tick++);
    const auto whileNotAnswering = module->TakeScanCounters();

    // Assert: polled every 8, 16, 32 and 64 ticks before it is every 128
    TEST_ASSERT_EQUAL(4, whileStopping.Scans);
    TEST_ASSERT_EQUAL(4, whileStopping.Failures);
    TEST_ASSERT_EQUAL(8, whileNotAnswering.Scans);
    TEST_ASSERT_EQUAL(0, whileNotAnswering.Failures);
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(Module_Tick_PollsButtonsAndInputsEveryFourTicks);
    RUN_TEST(Module_Tick_PollsOtherModulesEveryEightTicks);
    RUN_TEST(Module_Tick_ReturnsToItsOwnPriorityAfterAFailedPoll);
    RUN_TEST(Module_TakeScanCounters_CountsPollsAndRetriesSinceThePreviousCall);
    RUN_TEST(Module_TakeScanCounters_LeavesOutFailuresOnceKnownNotToAnswer);

    return UNITY_END();
}
