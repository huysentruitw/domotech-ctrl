#include <unity.h>
#include <memory>

#include <Filters/DimmerFilter.h>

void setUp(void)
{
    // Setup for each test
}

void tearDown(void)
{
    // Cleanup after each test
}

void DimmerFilter_Constructor_CreatesPins()
{
    // Arrange
    DimmerFilter filter;

    // Act
    // Assert
    TEST_ASSERT_EQUAL(1, filter.GetPinCount(PinDirection::Input));
    TEST_ASSERT_EQUAL(2, filter.GetPinCount(PinDirection::Output));

    auto togglePin = filter.GetPin(PinDirection::Input, 0).lock();
    auto controlPin = filter.GetPin(PinDirection::Output, 0).lock();
    auto feedbackPin = filter.GetPin(PinDirection::Output, 1).lock();

    TEST_ASSERT_NOT_NULL(togglePin.get());
    TEST_ASSERT_NOT_NULL(controlPin.get());
    TEST_ASSERT_NOT_NULL(feedbackPin.get());

    TEST_ASSERT_EQUAL(DigitalValue(false), togglePin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DimmerControlValue(0, 2), controlPin->GetStateAs<DimmerControlValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackPin->GetStateAs<DigitalValue>());
}

void DimmerFilter_ToggleInput_ChangesControlOutput()
{
    // Arrange
    DimmerFilter filter;

    auto togglePin = filter.GetPin(PinDirection::Input, 0).lock();
    auto controlPin = filter.GetPin(PinDirection::Output, 0).lock();
    auto feedbackPin = filter.GetPin(PinDirection::Output, 1).lock();

    // Act: Short press (true then false quickly, simulating < 300ms press)
    togglePin->SetState(DigitalValue(true));
    togglePin->SetState(DigitalValue(false));

    // Assert: After short press release, should toggle to 100% with 2 seconds fade time
    TEST_ASSERT_EQUAL(DimmerControlValue(100, 2), controlPin->GetStateAs<DimmerControlValue>());
    TEST_ASSERT_EQUAL(DigitalValue(true), feedbackPin->GetStateAs<DigitalValue>());

    // Act: Another short press
    togglePin->SetState(DigitalValue(true));
    togglePin->SetState(DigitalValue(false));

    // Assert: Should toggle back to 0% with 2 seconds fade time
    TEST_ASSERT_EQUAL(DimmerControlValue(0, 2), controlPin->GetStateAs<DimmerControlValue>());
    TEST_ASSERT_EQUAL(DigitalValue(false), feedbackPin->GetStateAs<DigitalValue>());
}

void DimmerFilter_LongPress_DimmsUpward()
{
    // Arrange
    DimmerFilter filter;

    auto togglePin = filter.GetPin(PinDirection::Input, 0).lock();
    auto controlPin = filter.GetPin(PinDirection::Output, 0).lock();

    // Start dimmer at 50%
    filter.SetState(DimmerControlValue(50, 0));
    TEST_ASSERT_EQUAL(50, controlPin->GetStateAs<DimmerControlValue>().GetPercentage());

    // Act: Long press - button press
    togglePin->SetState(DigitalValue(true));

    // Simulate button held - call Every100Ms through Filter interface to increment press duration
    // First call: duration = 1 (100ms)
    static_cast<Filter&>(filter).Every100Ms();
    TEST_ASSERT_EQUAL(50, controlPin->GetStateAs<DimmerControlValue>().GetPercentage());

    // Second call: duration = 2 (200ms)
    static_cast<Filter&>(filter).Every100Ms();
    TEST_ASSERT_EQUAL(50, controlPin->GetStateAs<DimmerControlValue>().GetPercentage());

    // Third call: duration = 3 (300ms) - should start dimming
    static_cast<Filter&>(filter).Every100Ms();
    TEST_ASSERT_EQUAL(52, controlPin->GetStateAs<DimmerControlValue>().GetPercentage());

    // Continue dimming up while button is held
    static_cast<Filter&>(filter).Every100Ms();
    TEST_ASSERT_EQUAL(54, controlPin->GetStateAs<DimmerControlValue>().GetPercentage());

    static_cast<Filter&>(filter).Every100Ms();
    TEST_ASSERT_EQUAL(56, controlPin->GetStateAs<DimmerControlValue>().GetPercentage());

    // Act: Button released after long press
    togglePin->SetState(DigitalValue(false));

    // Assert: Brightness should remain at 56%, dimming should stop
    TEST_ASSERT_EQUAL(56, controlPin->GetStateAs<DimmerControlValue>().GetPercentage());

    // Verify no further dimming after release
    static_cast<Filter&>(filter).Every100Ms();
    TEST_ASSERT_EQUAL(56, controlPin->GetStateAs<DimmerControlValue>().GetPercentage());
}

static void PressButton(DimmerFilter& filter, int durationInHundredMs)
{
    auto togglePin = filter.GetToggleInputPin().lock();

    togglePin->SetState(DigitalValue(true));
    for (int i = 0; i < durationInHundredMs; i++)
        static_cast<Filter&>(filter).Every100Ms();
    togglePin->SetState(DigitalValue(false));
}

static int GetPercentage(const DimmerFilter& filter)
{
    return filter.GetControlOutputPin().lock()->GetStateAs<DimmerControlValue>().GetPercentage();
}

static bool IsFeedbackOn(const DimmerFilter& filter)
{
    return filter.GetFeedbackOutputPin().lock()->GetStateAs<DigitalValue>() == DigitalValue(true);
}

void DimmerFilter_SecondLongPress_DimsDownward()
{
    DimmerFilter filter;
    filter.SetState(DimmerControlValue(50, 0));

    PressButton(filter, 5);
    TEST_ASSERT_EQUAL(56, GetPercentage(filter));

    PressButton(filter, 5);
    TEST_ASSERT_EQUAL(50, GetPercentage(filter));
}

void DimmerFilter_ThirdLongPress_DimsUpwardAgain()
{
    DimmerFilter filter;
    filter.SetState(DimmerControlValue(50, 0));

    PressButton(filter, 5);
    PressButton(filter, 5);
    PressButton(filter, 5);

    TEST_ASSERT_EQUAL(56, GetPercentage(filter));
}

void DimmerFilter_ShortPressesBetweenLongPresses_KeepDimmingDirectionAlternating()
{
    DimmerFilter filter;
    filter.SetState(DimmerControlValue(50, 0));

    PressButton(filter, 5);
    PressButton(filter, 1);
    PressButton(filter, 1);
    PressButton(filter, 5);

    TEST_ASSERT_EQUAL(50, GetPercentage(filter));
}

void DimmerFilter_LongPressWhenOff_TurnsOnAndDimsUpward()
{
    DimmerFilter filter;

    PressButton(filter, 5);

    TEST_ASSERT_EQUAL(6, GetPercentage(filter));
    TEST_ASSERT_TRUE(IsFeedbackOn(filter));
}

void DimmerFilter_LongPressAtMaximum_DimsDownward()
{
    DimmerFilter filter;
    filter.SetState(DimmerControlValue(100, 0));

    PressButton(filter, 5);

    TEST_ASSERT_EQUAL(94, GetPercentage(filter));
}

void DimmerFilter_LongPressAtMinimum_DimsUpward()
{
    DimmerFilter filter;
    filter.SetState(DimmerControlValue(DimmerFilter::MinimumDimPercentage, 0));

    PressButton(filter, 5);

    TEST_ASSERT_EQUAL(DimmerFilter::MinimumDimPercentage + 3 * DimmerFilter::DimStepPercentage, GetPercentage(filter));
}

void DimmerFilter_DimmingUpward_StopsAtMaximum()
{
    DimmerFilter filter;
    filter.SetState(DimmerControlValue(98, 0));

    PressButton(filter, 10);

    TEST_ASSERT_EQUAL(100, GetPercentage(filter));
}

void DimmerFilter_DimmingDownward_StopsAtMinimumAndStaysOn()
{
    DimmerFilter filter;
    filter.SetState(DimmerControlValue(100, 0));

    PressButton(filter, 150);

    TEST_ASSERT_EQUAL(DimmerFilter::MinimumDimPercentage, GetPercentage(filter));
    TEST_ASSERT_TRUE(IsFeedbackOn(filter));
}

void DimmerFilter_ShortPressAfterDimming_RestoresDimmedPercentage()
{
    DimmerFilter filter;
    filter.SetState(DimmerControlValue(50, 0));

    PressButton(filter, 5);
    PressButton(filter, 1);
    TEST_ASSERT_EQUAL(0, GetPercentage(filter));

    PressButton(filter, 1);
    TEST_ASSERT_EQUAL(56, GetPercentage(filter));
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(DimmerFilter_Constructor_CreatesPins);
    RUN_TEST(DimmerFilter_ToggleInput_ChangesControlOutput);
    RUN_TEST(DimmerFilter_LongPress_DimmsUpward);
    RUN_TEST(DimmerFilter_SecondLongPress_DimsDownward);
    RUN_TEST(DimmerFilter_ThirdLongPress_DimsUpwardAgain);
    RUN_TEST(DimmerFilter_ShortPressesBetweenLongPresses_KeepDimmingDirectionAlternating);
    RUN_TEST(DimmerFilter_LongPressWhenOff_TurnsOnAndDimsUpward);
    RUN_TEST(DimmerFilter_LongPressAtMaximum_DimsDownward);
    RUN_TEST(DimmerFilter_LongPressAtMinimum_DimsUpward);
    RUN_TEST(DimmerFilter_DimmingUpward_StopsAtMaximum);
    RUN_TEST(DimmerFilter_DimmingDownward_StopsAtMinimumAndStaysOn);
    RUN_TEST(DimmerFilter_ShortPressAfterDimming_RestoresDimmedPercentage);
    
    return UNITY_END();
}
