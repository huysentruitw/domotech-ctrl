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

int main()
{
    UNITY_BEGIN();

    RUN_TEST(Module_Tick_PollsButtonsAndInputsEveryFourTicks);
    RUN_TEST(Module_Tick_PollsOtherModulesEveryEightTicks);
    RUN_TEST(Module_Tick_ReturnsToItsOwnPriorityAfterAFailedPoll);

    return UNITY_END();
}
