#include <unity.h>

#include <PinNames.h>

#include <string>

void setUp(void)
{
}

void tearDown(void)
{
}

void TryParsePinNameKey_ParsesInputsAndOutputs()
{
    const auto input = TryParsePinNameKey("Input.0");
    TEST_ASSERT_TRUE(input.has_value());
    TEST_ASSERT_EQUAL(PinDirection::Input, input->Direction);
    TEST_ASSERT_EQUAL(0, input->Index);

    const auto output = TryParsePinNameKey("Output.15");
    TEST_ASSERT_TRUE(output.has_value());
    TEST_ASSERT_EQUAL(PinDirection::Output, output->Direction);
    TEST_ASSERT_EQUAL(15, output->Index);
}

void TryParsePinNameKey_RejectsOtherKeys()
{
    TEST_ASSERT_FALSE(TryParsePinNameKey("Type").has_value());
    TEST_ASSERT_FALSE(TryParsePinNameKey("Input.").has_value());
    TEST_ASSERT_FALSE(TryParsePinNameKey("Input.x").has_value());
    TEST_ASSERT_FALSE(TryParsePinNameKey("Input.1a").has_value());
    TEST_ASSERT_FALSE(TryParsePinNameKey("Input.256").has_value());
    TEST_ASSERT_FALSE(TryParsePinNameKey("Input.1000").has_value());
    TEST_ASSERT_FALSE(TryParsePinNameKey("input.0").has_value());
}

void IsValidPinName_AcceptsReadableNames()
{
    TEST_ASSERT_TRUE(IsValidPinName(""));
    TEST_ASSERT_TRUE(IsValidPinName("Living"));
    TEST_ASSERT_TRUE(IsValidPinName("Kitchen left = spots"));
    TEST_ASSERT_TRUE(IsValidPinName(std::string(MaxPinNameLength, 'x')));
}

void IsValidPinName_RejectsWhatTheFilesCannotCarry()
{
    TEST_ASSERT_FALSE(IsValidPinName("Kitchen, left"));
    TEST_ASSERT_FALSE(IsValidPinName("Two\nlines"));
    TEST_ASSERT_FALSE(IsValidPinName(" Padded"));
    TEST_ASSERT_FALSE(IsValidPinName("Padded "));
    TEST_ASSERT_FALSE(IsValidPinName(std::string(MaxPinNameLength + 1, 'x')));
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(TryParsePinNameKey_ParsesInputsAndOutputs);
    RUN_TEST(TryParsePinNameKey_RejectsOtherKeys);
    RUN_TEST(IsValidPinName_AcceptsReadableNames);
    RUN_TEST(IsValidPinName_RejectsWhatTheFilesCannotCarry);

    return UNITY_END();
}
