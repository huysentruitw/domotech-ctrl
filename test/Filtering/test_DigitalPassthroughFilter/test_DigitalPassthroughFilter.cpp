#include <unity.h>
#include <memory>

#include <Filters/DigitalPassthroughFilter.h>
#include <Modules/RelaisModule.h>

#include <algorithm>

#include "../../Mocks/MockBus.h"

void setUp(void)
{
    // Setup for each test
}

void tearDown(void)
{
    // Cleanup after each test
}

void DigitalPassthroughFilter_Constructor_CreatesPins()
{
    // Arrange
    DigitalPassthroughFilter filter;

    // Act
    // Assert
    TEST_ASSERT_EQUAL(1, filter.GetPinCount(PinDirection::Input));
    TEST_ASSERT_EQUAL(1, filter.GetPinCount(PinDirection::Output));

    auto inputPin = filter.GetPin(PinDirection::Input, 0).lock();
    auto outputPin = filter.GetPin(PinDirection::Output, 0).lock();

    TEST_ASSERT_NOT_NULL(inputPin.get());
    TEST_ASSERT_NOT_NULL(outputPin.get());

    // Default states
    TEST_ASSERT_EQUAL(DigitalValue(false), inputPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), outputPin->GetStateAs<DigitalValue>());
}

void DigitalPassthroughFilter_InputChangesOutput()
{
    // Arrange
    DigitalPassthroughFilter filter;
    auto inputPin = filter.GetPin(PinDirection::Input, 0).lock();
    auto outputPin = filter.GetPin(PinDirection::Output, 0).lock();

    // Act: Set input to true
    inputPin->SetState(DigitalValue(true));

    // Assert: Output should now be true
    TEST_ASSERT_EQUAL(DigitalValue(true), outputPin->GetStateAs<DigitalValue>());

    // Act: Set input to false
    inputPin->SetState(DigitalValue(false));

    // Assert: Output should now be false
    TEST_ASSERT_EQUAL(DigitalValue(false), outputPin->GetStateAs<DigitalValue>());
}

// Commands of a relay module, for the relay with this index
static uint16_t RelayOn(int index) { return 0x01 | (index << 4); }
static uint16_t RelayOff(int index) { return 0x02 | (index << 4); }

static long CountSent(const MockBus& bus, uint16_t command)
{
    return std::count(bus.SentData.begin(), bus.SentData.end(), command);
}

void DigitalPassthroughFilter_Restart_SendsTheStateOfTheInput()
{
    for (const bool on : { true, false })
    {
        // Arrange
        MockBus bus;
        bus.SucceedsWhenQueueIsEmpty = true;
        RelaisModule module(bus, 0x10, 8);
        DigitalPassthroughFilter filter;
        TEST_ASSERT_TRUE(Pin::Connect(module.GetPin(PinDirection::Input, 0), filter.GetOutputPin()));

        // Act: the first poll of the input takes a moment
        for (auto i = 0; i < 5; i++) static_cast<Filter&>(filter).Every100Ms();
        filter.GetInputPin().lock()->SetState(DigitalValue(on));
        for (auto i = 0; i < 100; i++) static_cast<Filter&>(filter).Every100Ms();

        // Assert
        TEST_ASSERT_EQUAL(on ? 0 : 1, CountSent(bus, RelayOff(0)));
        TEST_ASSERT_EQUAL(on, CountSent(bus, RelayOn(0)) > 0);
    }
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(DigitalPassthroughFilter_Constructor_CreatesPins);
    RUN_TEST(DigitalPassthroughFilter_InputChangesOutput);
    RUN_TEST(DigitalPassthroughFilter_Restart_SendsTheStateOfTheInput);

    return UNITY_END();
}
