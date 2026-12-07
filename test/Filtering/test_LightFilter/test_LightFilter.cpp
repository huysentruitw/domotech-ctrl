#include <unity.h>
#include <memory>

#include <Filters/LightFilter.h>
#include <PinFactory.h>
#include "../../Helpers/NodePins.h"

void setUp(void)
{
    // Setup for each test
}

void tearDown(void)
{
    // Cleanup after each test
}

void LightFilter_Constructor_CreatesPins()
{
    // Arrange
    LightFilter filter;

    // Act
    auto inputPins = GetInputPins(filter);
    auto outputPins = GetOutputPins(filter);

    // Assert
    TEST_ASSERT_EQUAL(2, inputPins.size());
    TEST_ASSERT_EQUAL(2, outputPins.size());

    auto togglePin = inputPins[0].lock();
    auto feedbackInputPin = inputPins[1].lock();
    auto controlPin = outputPins[0].lock();
    auto feedbackOutputPin = outputPins[1].lock();

    TEST_ASSERT_NOT_NULL(togglePin.get());
    TEST_ASSERT_NOT_NULL(feedbackInputPin.get());
    TEST_ASSERT_NOT_NULL(controlPin.get());
    TEST_ASSERT_NOT_NULL(feedbackOutputPin.get());

    TEST_ASSERT_EQUAL(DigitalValue(false), togglePin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackInputPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), controlPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackOutputPin->GetStateAs<DigitalValue>());
}

void LightFilter_ToggleInput_ChangesControlOutput()
{
    // Arrange
    LightFilter filter;
    auto inputPins = GetInputPins(filter);
    auto outputPins = GetOutputPins(filter);

    auto togglePin = inputPins[0].lock();
    auto controlPin = outputPins[0].lock();
    auto feedbackOutputPin = outputPins[1].lock();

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

void LightFilter_FeedbackInput_ForwardsToFeedbackOutput()
{
    // Arrange
    LightFilter filter;
    auto inputPins = GetInputPins(filter);
    auto outputPins = GetOutputPins(filter);

    auto togglePin = inputPins[0].lock();
    auto feedbackInputPin = inputPins[1].lock();
    auto feedbackOutputPin = outputPins[1].lock();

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

int main()
{
    UNITY_BEGIN();
    
    RUN_TEST(LightFilter_Constructor_CreatesPins);
    RUN_TEST(LightFilter_ToggleInput_ChangesControlOutput);
    RUN_TEST(LightFilter_FeedbackInput_ForwardsToFeedbackOutput);

    return UNITY_END();
}
