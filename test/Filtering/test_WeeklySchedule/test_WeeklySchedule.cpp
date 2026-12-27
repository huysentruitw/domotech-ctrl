#include <unity.h>

#include <WeeklySchedule.h>

#include <ctime>
#include <string>

namespace
{
    constexpr std::string_view Values[] = { "Day", "Night" };
    constexpr uint8_t Day = 0;
    constexpr uint8_t Night = 1;

    bool IsValid(std::string_view text)
    {
        return WeeklySchedule(Values).TrySet(text);
    }

    WeeklySchedule Parse(std::string_view text)
    {
        WeeklySchedule schedule(Values);
        TEST_ASSERT_TRUE(schedule.TrySet(text));
        return schedule;
    }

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

    void AssertLastSwitchTime(uint16_t expectedMinute, uint8_t expectedValue, const WeeklySchedule& schedule, const struct tm& now)
    {
        const auto last = schedule.TryGetLastSwitchTime(now);
        TEST_ASSERT_TRUE(last.has_value());
        TEST_ASSERT_EQUAL(expectedMinute, last->MinuteOfWeek);
        TEST_ASSERT_EQUAL(expectedValue, last->Value);
    }
}

void setUp(void)
{
}

void tearDown(void)
{
}

void WeeklySchedule_Parse_FormatsTheSameText()
{
    for (const std::string text : { "", "1 00:00 Day", "12345 05:45 Day,12345 08:00 Night,67 23:59 Night" })
    {
        TEST_ASSERT_EQUAL_STRING(text.c_str(), Parse(text).Format().c_str());
    }
}

void WeeklySchedule_Format_SortsTheDays()
{
    TEST_ASSERT_EQUAL_STRING("167 08:00 Day", Parse("716 08:00 Day").Format().c_str());
}

void WeeklySchedule_Parse_InvalidText_Fails()
{
    for (const auto* text : {
        "Day", "05:45 Day", " 05:45 Day", "12345 05:45", "0 05:45 Day", "8 05:45 Day", "11 05:45 Day",
        "1 5:45 Day", "1 24:00 Day", "1 05:60 Day", "1 05.45 Day", "1 -5:45 Day", "1  05:45 Day",
        "1 05:45 Off", "1 05:45 day", "1 05:45 Day,", ",1 05:45 Day", "1 05:45 Day;2 05:45 Day" })
    {
        TEST_ASSERT_FALSE_MESSAGE(IsValid(text), text);
    }
}

void WeeklySchedule_Parse_InvalidText_KeepsWhatItHad()
{
    // Arrange
    auto schedule = Parse("1 05:45 Day");

    // Act & Assert
    TEST_ASSERT_FALSE(schedule.TrySet("2 08:00 Night,2 25:00 Day"));
    TEST_ASSERT_EQUAL_STRING("1 05:45 Day", schedule.Format().c_str());
}

void WeeklySchedule_WithoutValues_CanOnlyBeEmpty()
{
    TEST_ASSERT_TRUE(WeeklySchedule().TrySet(""));
    TEST_ASSERT_FALSE(WeeklySchedule().TrySet("1 05:45 Day"));
    TEST_ASSERT_FALSE(WeeklySchedule().TrySet("1 05:45 "));
}

void WeeklySchedule_Parse_TwoEntriesAtTheSameTime_Fails()
{
    TEST_ASSERT_FALSE(IsValid("12345 05:45 Day,5 05:45 Night"));
    TEST_ASSERT_TRUE(IsValid("12345 05:45 Day,6 05:45 Night"));
}

void WeeklySchedule_Parse_TooManyEntries_Fails()
{
    // Arrange
    std::string text;
    for (size_t i = 0; i < WeeklySchedule::MaxEntries; i++)
        text.append(i == 0 ? "" : ",").append("1 00:").append(i < 10 ? "0" : "").append(std::to_string(i)).append(" Day");

    // Act & Assert
    TEST_ASSERT_TRUE(IsValid(text));
    TEST_ASSERT_FALSE(IsValid(text + ",2 00:00 Day"));
}

void WeeklySchedule_LastSwitchTime_Empty_IsNothing()
{
    TEST_ASSERT_FALSE(WeeklySchedule().TryGetLastSwitchTime(At(0, 0, 0)).has_value());
}

void WeeklySchedule_LastSwitchTime_IncludesTheMinuteItself()
{
    // Arrange
    const auto schedule = Parse("12345 08:00 Night,12345 05:45 Day");

    // Act & Assert
    AssertLastSwitchTime(MinuteOfWeek(0, 8, 0), Night, schedule, At(1, 5, 44));
    AssertLastSwitchTime(MinuteOfWeek(1, 5, 45), Day, schedule, At(1, 5, 45));
    AssertLastSwitchTime(MinuteOfWeek(1, 5, 45), Day, schedule, At(1, 7, 59));
    AssertLastSwitchTime(MinuteOfWeek(1, 8, 0), Night, schedule, At(1, 8, 0));
}

void WeeklySchedule_LastSwitchTime_BeforeTheFirstOfTheWeek_IsInTheWeekBefore()
{
    // Arrange
    const auto schedule = Parse("1 05:45 Day,5 22:00 Night");

    // Act & Assert
    AssertLastSwitchTime(MinuteOfWeek(4, 22, 0), Night, schedule, At(0, 0, 0));
    AssertLastSwitchTime(MinuteOfWeek(4, 22, 0), Night, schedule, At(6, 23, 59));
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(WeeklySchedule_Parse_FormatsTheSameText);
    RUN_TEST(WeeklySchedule_Format_SortsTheDays);
    RUN_TEST(WeeklySchedule_Parse_InvalidText_Fails);
    RUN_TEST(WeeklySchedule_Parse_InvalidText_KeepsWhatItHad);
    RUN_TEST(WeeklySchedule_WithoutValues_CanOnlyBeEmpty);
    RUN_TEST(WeeklySchedule_Parse_TwoEntriesAtTheSameTime_Fails);
    RUN_TEST(WeeklySchedule_Parse_TooManyEntries_Fails);
    RUN_TEST(WeeklySchedule_LastSwitchTime_Empty_IsNothing);
    RUN_TEST(WeeklySchedule_LastSwitchTime_IncludesTheMinuteItself);
    RUN_TEST(WeeklySchedule_LastSwitchTime_BeforeTheFirstOfTheWeek_IsInTheWeekBefore);

    return UNITY_END();
}
