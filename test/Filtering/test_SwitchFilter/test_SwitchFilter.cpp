#include <unity.h>
#include <memory>

#include <Filters/SwitchFilter.h>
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

void SwitchFilter_Constructor_CreatesPins()
{
    // Arrange
    SwitchFilter filter;

    // Act
    // Assert
    TEST_ASSERT_EQUAL(4, filter.GetPinCount(PinDirection::Input));
    TEST_ASSERT_EQUAL(2, filter.GetPinCount(PinDirection::Output));

    auto togglePin = filter.GetPin(PinDirection::Input, 0).lock();
    auto feedbackInputPin = filter.GetPin(PinDirection::Input, 1).lock();
    auto onPin = filter.GetPin(PinDirection::Input, 2).lock();
    auto offPin = filter.GetPin(PinDirection::Input, 3).lock();
    auto controlPin = filter.GetPin(PinDirection::Output, 0).lock();
    auto feedbackOutputPin = filter.GetPin(PinDirection::Output, 1).lock();

    TEST_ASSERT_NOT_NULL(togglePin.get());
    TEST_ASSERT_NOT_NULL(feedbackInputPin.get());
    TEST_ASSERT_NOT_NULL(onPin.get());
    TEST_ASSERT_NOT_NULL(offPin.get());
    TEST_ASSERT_NOT_NULL(controlPin.get());
    TEST_ASSERT_NOT_NULL(feedbackOutputPin.get());

    TEST_ASSERT_EQUAL(DigitalValue(false), togglePin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackInputPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), onPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), offPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackOutputPin->GetStateAs<DigitalValue>());
}

void SwitchFilter_ToggleInput_ChangesControlOutput()
{
    // Arrange
    SwitchFilter filter;

    auto togglePin = filter.GetPin(PinDirection::Input, 0).lock();
    auto controlPin = filter.GetPin(PinDirection::Output, 0).lock();
    auto feedbackOutputPin = filter.GetPin(PinDirection::Output, 1).lock();

    // Act: Set toggle input to true
    togglePin->SetState(DigitalValue(true));

    // Assert: Control & feedback output should now be true
    TEST_ASSERT_EQUAL(DigitalValue(true), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(true), feedbackOutputPin->GetStateAs<DigitalValue>());

    // Act: Set toggle input to false
    togglePin->SetState(DigitalValue(false));

    // Assert: Control & feedback output should still be true
    TEST_ASSERT_EQUAL(DigitalValue(true), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(true), feedbackOutputPin->GetStateAs<DigitalValue>());

    // Act: Set toggle input to true again
    togglePin->SetState(DigitalValue(true));

    // Assert: Control & feedback output should now be false
    TEST_ASSERT_EQUAL(DigitalValue(false), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackOutputPin->GetStateAs<DigitalValue>());

    // Act: Set toggle input to false again
    togglePin->SetState(DigitalValue(false));

    // Assert: Control & feedback output should still be false
    TEST_ASSERT_EQUAL(DigitalValue(false), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackOutputPin->GetStateAs<DigitalValue>());
}

void SwitchFilter_FeedbackInput_ForwardsToFeedbackOutput()
{
    // Arrange
    SwitchFilter filter;

    auto togglePin = filter.GetPin(PinDirection::Input, 0).lock();
    auto feedbackInputPin = filter.GetPin(PinDirection::Input, 1).lock();
    auto feedbackOutputPin = filter.GetPin(PinDirection::Output, 1).lock();

    auto testFeedbackPin = PinFactory::CreateOutputPin<DigitalValue>();
    Pin::Connect(feedbackInputPin, testFeedbackPin);

    // Assert: Initial state of feedback output is false
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackOutputPin->GetStateAs<DigitalValue>());

    // Act & Assert: Toggle filter does not change feedback output because feedback input is connected
    togglePin->SetState(DigitalValue(true));
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackOutputPin->GetStateAs<DigitalValue>());

    // Act & Assert: On feedback true, feedback input is forwarded to feedback output
    testFeedbackPin->SetState(DigitalValue(true));
    TEST_ASSERT_EQUAL(DigitalValue(true), feedbackOutputPin->GetStateAs<DigitalValue>());

    // Act & Assert: On feedback false, feedback input is forwarded to feedback output
    testFeedbackPin->SetState(DigitalValue(false));
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackOutputPin->GetStateAs<DigitalValue>());
}

void SwitchFilter_OnInput_SwitchesOnAndStaysOn()
{
    // Arrange
    SwitchFilter filter;

    auto onPin = filter.GetOnInputPin().lock();
    auto controlPin = filter.GetControlOutputPin().lock();
    auto feedbackOutputPin = filter.GetFeedbackOutputPin().lock();

    // Act & Assert: A pulse switches on, its end changes nothing
    onPin->SetState(DigitalValue(true));
    TEST_ASSERT_EQUAL(DigitalValue(true), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(true), feedbackOutputPin->GetStateAs<DigitalValue>());

    onPin->SetState(DigitalValue(false));
    TEST_ASSERT_EQUAL(DigitalValue(true), controlPin->GetStateAs<DigitalValue>());

    // Act & Assert: A second pulse keeps it on
    onPin->SetState(DigitalValue(true));
    TEST_ASSERT_EQUAL(DigitalValue(true), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(true), feedbackOutputPin->GetStateAs<DigitalValue>());
}

void SwitchFilter_OffInput_SwitchesOffAndStaysOff()
{
    // Arrange
    SwitchFilter filter;
    filter.SetState(DigitalValue(true));

    auto offPin = filter.GetOffInputPin().lock();
    auto controlPin = filter.GetControlOutputPin().lock();
    auto feedbackOutputPin = filter.GetFeedbackOutputPin().lock();

    // Act & Assert: A pulse switches off, its end changes nothing
    offPin->SetState(DigitalValue(true));
    TEST_ASSERT_EQUAL(DigitalValue(false), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackOutputPin->GetStateAs<DigitalValue>());

    offPin->SetState(DigitalValue(false));
    TEST_ASSERT_EQUAL(DigitalValue(false), controlPin->GetStateAs<DigitalValue>());

    // Act & Assert: A second pulse keeps it off
    offPin->SetState(DigitalValue(true));
    TEST_ASSERT_EQUAL(DigitalValue(false), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackOutputPin->GetStateAs<DigitalValue>());
}

void SwitchFilter_OnAndOffInputsHeld_LastPulseWins()
{
    // Arrange
    SwitchFilter filter;

    auto togglePin = filter.GetToggleInputPin().lock();
    auto onPin = filter.GetOnInputPin().lock();
    auto offPin = filter.GetOffInputPin().lock();
    auto controlPin = filter.GetControlOutputPin().lock();

    // Act & Assert: Off wins while the on input is still held
    onPin->SetState(DigitalValue(true));
    offPin->SetState(DigitalValue(true));
    TEST_ASSERT_EQUAL(DigitalValue(false), controlPin->GetStateAs<DigitalValue>());

    // Act & Assert: Releasing the off input does not switch back on
    offPin->SetState(DigitalValue(false));
    TEST_ASSERT_EQUAL(DigitalValue(false), controlPin->GetStateAs<DigitalValue>());

    // Act & Assert: The toggle input still works while the on input is held
    togglePin->SetState(DigitalValue(true));
    TEST_ASSERT_EQUAL(DigitalValue(true), controlPin->GetStateAs<DigitalValue>());
}

void SwitchFilter_OnAndOffInputs_FeedbackConnected_WaitForFeedback()
{
    // Arrange
    SwitchFilter filter;

    auto onPin = filter.GetOnInputPin().lock();
    auto offPin = filter.GetOffInputPin().lock();
    auto controlPin = filter.GetControlOutputPin().lock();
    auto feedbackOutputPin = filter.GetFeedbackOutputPin().lock();

    auto testFeedbackPin = PinFactory::CreateOutputPin<DigitalValue>();
    Pin::Connect(filter.GetFeedbackInputPin(), testFeedbackPin);

    // Act & Assert: On changes the control output, the feedback output follows the feedback input
    onPin->SetState(DigitalValue(true));
    TEST_ASSERT_EQUAL(DigitalValue(true), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackOutputPin->GetStateAs<DigitalValue>());

    testFeedbackPin->SetState(DigitalValue(true));
    TEST_ASSERT_EQUAL(DigitalValue(true), feedbackOutputPin->GetStateAs<DigitalValue>());

    // Act & Assert: Same for off
    offPin->SetState(DigitalValue(true));
    TEST_ASSERT_EQUAL(DigitalValue(false), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(true), feedbackOutputPin->GetStateAs<DigitalValue>());

    testFeedbackPin->SetState(DigitalValue(false));
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackOutputPin->GetStateAs<DigitalValue>());
}

void SwitchFilter_GetPin_ReturnsPinByDirectionAndIndex()
{
    // Arrange
    SwitchFilter filter;

    // Act & Assert
    TEST_ASSERT_EQUAL(4, filter.GetPinCount(PinDirection::Input));
    TEST_ASSERT_EQUAL(2, filter.GetPinCount(PinDirection::Output));
    TEST_ASSERT_TRUE(filter.GetPin(PinDirection::Input, 0).lock() == filter.GetToggleInputPin().lock());
    TEST_ASSERT_TRUE(filter.GetPin(PinDirection::Input, 2).lock() == filter.GetOnInputPin().lock());
    TEST_ASSERT_TRUE(filter.GetPin(PinDirection::Input, 3).lock() == filter.GetOffInputPin().lock());
    TEST_ASSERT_TRUE(filter.GetPin(PinDirection::Output, 1).lock() == filter.GetFeedbackOutputPin().lock());
}

void SwitchFilter_GetPin_OutOfRange_ReturnsEmpty()
{
    // Arrange
    SwitchFilter filter;

    // Act & Assert
    TEST_ASSERT_TRUE(filter.GetPin(PinDirection::Input, 4).expired());
    TEST_ASSERT_TRUE(filter.GetPin(PinDirection::Output, 2).expired());
}

// Without feedback, the controller does not know that a relay is still on after a restart
void SwitchFilter_OffInput_AlreadyOff_IsSentAgain()
{
    // Arrange
    MockBus bus;
    RelaisModule module(bus, 0x10, 8);
    SwitchFilter filter;
    TEST_ASSERT_TRUE(Pin::Connect(module.GetPin(PinDirection::Input, 0), filter.GetControlOutputPin()));
    bus.QueueResponse({ .Success = true });

    // Act
    filter.GetOffInputPin().lock()->SetState(DigitalValue(true));

    // Assert
    TEST_ASSERT_TRUE(bus.ExchangeCalled);
    TEST_ASSERT_EQUAL(0x02, bus.LastExchangeData);
}

int main()
{
    UNITY_BEGIN();
    
    RUN_TEST(SwitchFilter_Constructor_CreatesPins);
    RUN_TEST(SwitchFilter_ToggleInput_ChangesControlOutput);
    RUN_TEST(SwitchFilter_FeedbackInput_ForwardsToFeedbackOutput);
    RUN_TEST(SwitchFilter_OnInput_SwitchesOnAndStaysOn);
    RUN_TEST(SwitchFilter_OffInput_SwitchesOffAndStaysOff);
    RUN_TEST(SwitchFilter_OnAndOffInputsHeld_LastPulseWins);
    RUN_TEST(SwitchFilter_OnAndOffInputs_FeedbackConnected_WaitForFeedback);

    RUN_TEST(SwitchFilter_GetPin_ReturnsPinByDirectionAndIndex);
    RUN_TEST(SwitchFilter_GetPin_OutOfRange_ReturnsEmpty);
    RUN_TEST(SwitchFilter_OffInput_AlreadyOff_IsSentAgain);
    
    return UNITY_END();
}
