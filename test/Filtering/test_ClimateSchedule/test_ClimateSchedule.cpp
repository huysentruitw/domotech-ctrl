#include <unity.h>

#include <Filters/ClimateSchedule.h>

#include <ctime>
#include <string>

namespace
{
    // Day 0 is Monday
    constexpr uint16_t MinuteOfWeek(int day, int hours, int minutes)
    {
        return (day * 24 + hours) * 60 + minutes;
    }

    struct tm At(int day, int hours, int minutes)
    {
        struct tm time = {};
        time.tm_wday = (day + 1) % 7; // Counts from Sunday
        time.tm_hour = hours;
        time.tm_min = minutes;
        return time;
    }

    void AssertLastSwitchTime(uint16_t expectedMinute, ClimatePreset expectedPreset, const ClimateSchedule& schedule, const struct tm& now)
    {
        const auto last = schedule.TryGetLastSwitchTime(now);
        TEST_ASSERT_TRUE(last.has_value());
        TEST_ASSERT_EQUAL(expectedMinute, last->MinuteOfWeek);
        TEST_ASSERT_EQUAL(expectedPreset, last->Preset);
    }
}

void setUp(void)
{
}

void tearDown(void)
{
}

void ClimateSchedule_Parse_FormatsTheSameText()
{
    for (const std::string text : { "", "1 00:00 Day", "12345 05:45 Day,12345 08:00 Night,67 23:59 Night" })
    {
        const auto schedule = ClimateSchedule::TryParse(text);
        TEST_ASSERT_TRUE(schedule.has_value());
        TEST_ASSERT_EQUAL_STRING(text.c_str(), schedule->Format().c_str());
    }
}

void ClimateSchedule_Format_SortsTheDays()
{
    TEST_ASSERT_EQUAL_STRING("167 08:00 Day", ClimateSchedule::TryParse("716 08:00 Day")->Format().c_str());
}

void ClimateSchedule_Parse_InvalidText_Fails()
{
    for (const auto* text : {
        "Day", "05:45 Day", " 05:45 Day", "12345 05:45", "0 05:45 Day", "8 05:45 Day", "11 05:45 Day",
        "1 5:45 Day", "1 24:00 Day", "1 05:60 Day", "1 05.45 Day", "1 -5:45 Day", "1  05:45 Day",
        "1 05:45 Off", "1 05:45 day", "1 05:45 Day,", ",1 05:45 Day", "1 05:45 Day;2 05:45 Day" })
    {
        TEST_ASSERT_FALSE_MESSAGE(ClimateSchedule::TryParse(text).has_value(), text);
    }
}

void ClimateSchedule_Parse_TwoEntriesAtTheSameTime_Fails()
{
    TEST_ASSERT_FALSE(ClimateSchedule::TryParse("12345 05:45 Day,5 05:45 Night").has_value());
    TEST_ASSERT_TRUE(ClimateSchedule::TryParse("12345 05:45 Day,6 05:45 Night").has_value());
}

void ClimateSchedule_Parse_TooManyEntries_Fails()
{
    // Arrange
    std::string text;
    for (size_t i = 0; i < ClimateSchedule::MaxEntries; i++)
        text.append(i == 0 ? "" : ",").append("1 00:").append(i < 10 ? "0" : "").append(std::to_string(i)).append(" Day");

    // Act & Assert
    TEST_ASSERT_TRUE(ClimateSchedule::TryParse(text).has_value());
    TEST_ASSERT_FALSE(ClimateSchedule::TryParse(text + ",2 00:00 Day").has_value());
}

void ClimateSchedule_LastSwitchTime_Empty_IsNothing()
{
    TEST_ASSERT_FALSE(ClimateSchedule().TryGetLastSwitchTime(At(0, 0, 0)).has_value());
}

void ClimateSchedule_LastSwitchTime_IncludesTheMinuteItself()
{
    // Arrange
    const auto schedule = ClimateSchedule::TryParse("12345 08:00 Night,12345 05:45 Day");

    // Act & Assert
    AssertLastSwitchTime(MinuteOfWeek(0, 8, 0), ClimatePreset::Night, *schedule, At(1, 5, 44));
    AssertLastSwitchTime(MinuteOfWeek(1, 5, 45), ClimatePreset::Day, *schedule, At(1, 5, 45));
    AssertLastSwitchTime(MinuteOfWeek(1, 5, 45), ClimatePreset::Day, *schedule, At(1, 7, 59));
    AssertLastSwitchTime(MinuteOfWeek(1, 8, 0), ClimatePreset::Night, *schedule, At(1, 8, 0));
}

void ClimateSchedule_LastSwitchTime_BeforeTheFirstOfTheWeek_IsInTheWeekBefore()
{
    // Arrange
    const auto schedule = ClimateSchedule::TryParse("1 05:45 Day,5 22:00 Night");

    // Act & Assert
    AssertLastSwitchTime(MinuteOfWeek(4, 22, 0), ClimatePreset::Night, *schedule, At(0, 0, 0));
    AssertLastSwitchTime(MinuteOfWeek(4, 22, 0), ClimatePreset::Night, *schedule, At(6, 23, 59));
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(ClimateSchedule_Parse_FormatsTheSameText);
    RUN_TEST(ClimateSchedule_Format_SortsTheDays);
    RUN_TEST(ClimateSchedule_Parse_InvalidText_Fails);
    RUN_TEST(ClimateSchedule_Parse_TwoEntriesAtTheSameTime_Fails);
    RUN_TEST(ClimateSchedule_Parse_TooManyEntries_Fails);
    RUN_TEST(ClimateSchedule_LastSwitchTime_Empty_IsNothing);
    RUN_TEST(ClimateSchedule_LastSwitchTime_IncludesTheMinuteItself);
    RUN_TEST(ClimateSchedule_LastSwitchTime_BeforeTheFirstOfTheWeek_IsInTheWeekBefore);

    return UNITY_END();
}
