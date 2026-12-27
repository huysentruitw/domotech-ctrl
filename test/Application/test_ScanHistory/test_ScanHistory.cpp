#include <unity.h>

#include <ScanHistory.h>

#include <algorithm>
#include <string>

namespace
{
    constexpr char Header[] = "SecondsAgo,Scans,Retries,Failures\n";

    void PassSeconds(ScanHistory& history, int seconds) noexcept
    {
        for (int i = 0; i < seconds * 10; i++)
            history.Every100Ms();
    }

    void AddMinute(ScanHistory& history, uint32_t scans) noexcept
    {
        history.Add({ .Scans = scans });
        PassSeconds(history, 60);
    }
}

void setUp(void)
{
}

void tearDown(void)
{
}

void ScanHistory_FirstMinuteNotOver_IsEmpty()
{
    // Arrange
    ScanHistory history;
    history.Add({ .Scans = 10 });

    // Act
    PassSeconds(history, 59);

    // Assert
    TEST_ASSERT_EQUAL_STRING(Header, history.Describe().c_str());
}

void ScanHistory_FinishedMinutes_AreListedOldestFirst()
{
    // Arrange
    ScanHistory history;

    // Act
    history.Add({ .Scans = 10, .Retries = 1 });
    history.Add({ .Scans = 20, .Retries = 2, .Failures = 3 });
    PassSeconds(history, 60);
    history.Add({ .Scans = 40 });
    PassSeconds(history, 65);

    // Assert
    const auto expected = std::string(Header) + "65,30,3,3\n5,40,0,0\n";
    TEST_ASSERT_EQUAL_STRING(expected.c_str(), history.Describe().c_str());
}

void ScanHistory_MoreThanADay_ForgetsTheOldestMinutes()
{
    // Arrange
    ScanHistory history;

    // Act
    for (size_t i = 0; i < ScanHistory::MaxMinutes + 2; i++)
        AddMinute(history, i);

    // Assert
    const auto text = history.Describe();
    TEST_ASSERT_EQUAL(1 + ScanHistory::MaxMinutes, std::count(text.begin(), text.end(), '\n'));
    TEST_ASSERT_EQUAL(0, text.find(std::string(Header) + "86340,2,0,0\n86280,3,0,0\n"));
    TEST_ASSERT_TRUE(text.ends_with("\n60,1440,0,0\n0,1441,0,0\n"));
}

void ScanHistory_CountTooHigh_IsClamped()
{
    // Arrange
    ScanHistory history;

    // Act
    AddMinute(history, 70000);

    // Assert
    const auto expected = std::string(Header) + "0,65535,0,0\n";
    TEST_ASSERT_EQUAL_STRING(expected.c_str(), history.Describe().c_str());
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(ScanHistory_FirstMinuteNotOver_IsEmpty);
    RUN_TEST(ScanHistory_FinishedMinutes_AreListedOldestFirst);
    RUN_TEST(ScanHistory_MoreThanADay_ForgetsTheOldestMinutes);
    RUN_TEST(ScanHistory_CountTooHigh_IsClamped);

    return UNITY_END();
}
