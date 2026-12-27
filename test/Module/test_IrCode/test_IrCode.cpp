#include <unity.h>

#include <IrCode.h>

#include <string>

namespace
{
    bool Matches(std::string_view learned, std::string_view received)
    {
        return IrCode::TryParse(learned)->Matches(*IrCode::TryParse(received));
    }

    bool StartsWith(std::string_view learned, std::string_view received)
    {
        return IrCode::TryParse(learned)->StartsWith(*IrCode::TryParse(received));
    }
}

void setUp(void)
{
}

void tearDown(void)
{
}

void IrCode_ParseAndFormat_RoundTrips()
{
    TEST_ASSERT_EQUAL_STRING("F81113", IrCode::TryParse("F81113")->Format().c_str());
    TEST_ASSERT_TRUE(IrCode::TryParse(std::string(IrCode::MaxLengths, '1')).has_value());
}

void IrCode_TryParse_Invalid_Fails()
{
    TEST_ASSERT_FALSE(IrCode::TryParse("").has_value());
    TEST_ASSERT_FALSE(IrCode::TryParse("F80").has_value());
    TEST_ASSERT_FALSE(IrCode::TryParse("F8X").has_value());
    TEST_ASSERT_FALSE(IrCode::TryParse(std::string(IrCode::MaxLengths + 1, '1')).has_value());
}

void IrCode_Matches_AllowsSmallDifferences()
{
    TEST_ASSERT_TRUE(Matches("F81313", "F81313"));
    TEST_ASSERT_TRUE(Matches("F81313", "DA2212"));
    TEST_ASSERT_FALSE(Matches("F81313", "FB1313"));
}

void IrCode_Matches_TellsShortFromLongPauses()
{
    TEST_ASSERT_FALSE(Matches("F81113", "F81313")); // NEC
    TEST_ASSERT_FALSE(Matches("F81313", "F81113"));
    TEST_ASSERT_FALSE(Matches("F4447", "F4477")); // Sony
    TEST_ASSERT_FALSE(Matches("FF2226", "FF2266")); // Samsung
}

void IrCode_Matches_OtherLength_Fails()
{
    TEST_ASSERT_FALSE(Matches("F81313", "F8131"));
    TEST_ASSERT_FALSE(Matches("F8131", "F81313"));
}

void IrCode_StartsWith()
{
    TEST_ASSERT_TRUE(StartsWith("F81313", "F81"));
    TEST_ASSERT_TRUE(StartsWith("F81313", "F81313"));
    TEST_ASSERT_TRUE(IrCode::TryParse("F81313")->StartsWith(IrCode()));
    TEST_ASSERT_FALSE(StartsWith("F81313", "F83"));
    TEST_ASSERT_FALSE(StartsWith("F81313", "F813131"));
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(IrCode_ParseAndFormat_RoundTrips);
    RUN_TEST(IrCode_TryParse_Invalid_Fails);
    RUN_TEST(IrCode_Matches_AllowsSmallDifferences);
    RUN_TEST(IrCode_Matches_TellsShortFromLongPauses);
    RUN_TEST(IrCode_Matches_OtherLength_Fails);
    RUN_TEST(IrCode_StartsWith);

    return UNITY_END();
}
