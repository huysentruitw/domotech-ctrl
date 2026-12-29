#include <unity.h>

#include <ScanHistory.h>

#include "../../Mocks/MockUptimeClock.h"

#include <algorithm>
#include <string>

namespace
{
    constexpr char Header[] = "SecondsAgo=0\nScans,Retries,Failures\n";
    constexpr uint8_t Address = 11;
    constexpr uint8_t OtherAddress = 13;

    MockUptimeClock uptimeClock;

    void ExpectMinutes(int secondsAgo, const std::string& minutes, ScanHistory& history) noexcept
    {
        const auto expected = "SecondsAgo=" + std::to_string(secondsAgo) + "\nScans,Retries,Failures\n" + minutes;
        TEST_ASSERT_EQUAL_STRING(expected.c_str(), history.Describe().c_str());
    }

    void ExpectModules(const std::string& modules, const ScanHistory& history) noexcept
    {
        const auto expected = "Address,Scans,Retries,Failures\n" + modules;
        TEST_ASSERT_EQUAL_STRING(expected.c_str(), history.DescribeModules().c_str());
    }
}

void setUp(void)
{
    uptimeClock.SecondsSinceStart = 0;
}

void tearDown(void)
{
}

void ScanHistory_FirstMinuteNotOver_IsEmpty()
{
    // Arrange
    ScanHistory history(uptimeClock);
    history.OnAnswered(Address, 0);

    // Act
    uptimeClock.SecondsSinceStart += 59;

    // Assert
    ExpectMinutes(59, "", history);
}

void ScanHistory_FinishedMinutes_AreListedOldestFirst()
{
    // Arrange
    ScanHistory history(uptimeClock);

    // Act
    history.OnAnswered(Address, 0);
    history.OnAnswered(OtherAddress, 2);
    history.OnNotAnswered(Address);
    uptimeClock.SecondsSinceStart += 60;
    history.OnAnswered(Address, 0);
    uptimeClock.SecondsSinceStart += 65;

    // Assert
    ExpectMinutes(5, "3,2,1\n1\n", history);
}

void ScanHistory_MinutesWithoutScans_AreListedToo()
{
    // Arrange
    ScanHistory history(uptimeClock);

    // Act
    history.OnAnswered(Address, 0);
    uptimeClock.SecondsSinceStart = 3 * 60 + 10;
    history.OnAnswered(Address, 1);
    uptimeClock.SecondsSinceStart = 4 * 60;

    // Assert
    ExpectMinutes(0, "1\n0\n0\n1,1\n", history);
}

void ScanHistory_ModuleStopsAnswering_CountsOnlyItsFirstFailures()
{
    // Arrange
    ScanHistory history(uptimeClock);
    history.OnAnswered(Address, 0);
    history.OnAnswered(OtherAddress, 0);

    // Act
    for (int i = 0; i < 20; i++)
        history.OnNotAnswered(Address);
    history.OnNotAnswered(OtherAddress);
    uptimeClock.SecondsSinceStart += 60;

    // Assert
    ExpectMinutes(0, "23,0," + std::to_string(ScanHistory::MaxFailuresInARow + 1) + "\n", history);
}

void ScanHistory_ModuleAnswersAgain_CountsItsFailuresAgain()
{
    // Arrange
    ScanHistory history(uptimeClock);
    history.OnAnswered(Address, 0);
    for (int i = 0; i < 20; i++)
        history.OnNotAnswered(Address);
    uptimeClock.SecondsSinceStart += 60;

    // Act
    history.OnAnswered(Address, 0);
    history.OnNotAnswered(Address);
    uptimeClock.SecondsSinceStart += 60;

    // Assert
    ExpectMinutes(0, "21,0,5\n2,0,1\n", history);
}

void ScanHistory_AddressThatNeverAnswered_HasNoFailures()
{
    // Arrange
    ScanHistory history(uptimeClock);

    // Act: like when detecting modules
    for (int address = 1; address < 128; address++)
        history.OnNotAnswered(address);
    uptimeClock.SecondsSinceStart += 60;

    // Assert
    ExpectMinutes(0, "127\n", history);
}

void ScanHistory_MoreThanADay_ForgetsTheOldestMinutes()
{
    // Arrange
    ScanHistory history(uptimeClock);

    // Act: the number of retries tells the minutes apart
    for (size_t i = 0; i < ScanHistory::MaxMinutes + 2; i++)
    {
        history.OnAnswered(Address, i % 100);
        uptimeClock.SecondsSinceStart += 60;
    }

    // Assert
    const auto text = history.Describe();
    TEST_ASSERT_EQUAL(2 + ScanHistory::MaxMinutes, std::count(text.begin(), text.end(), '\n'));
    TEST_ASSERT_TRUE(text.starts_with(std::string(Header) + "1,2\n1,3\n"));
    TEST_ASSERT_TRUE(text.ends_with("\n1,40\n1,41\n"));
}

void ScanHistory_NoScansForMoreThanADay_ForgetsTheMinutesBefore()
{
    // Arrange
    ScanHistory history(uptimeClock);
    for (size_t i = 0; i < ScanHistory::MaxMinutes + 2; i++)
    {
        history.OnAnswered(Address, 1);
        uptimeClock.SecondsSinceStart += 60;
    }

    const auto expectOnlyZerosBefore = [&](const std::string& end)
    {
        const auto text = history.Describe();
        TEST_ASSERT_EQUAL(2 + ScanHistory::MaxMinutes, std::count(text.begin(), text.end(), '\n'));
        TEST_ASSERT_EQUAL(std::string::npos, text.find("1,1"));
        TEST_ASSERT_TRUE(text.ends_with("\n0\n" + end));
    };

    // Act & Assert
    uptimeClock.SecondsSinceStart += (ScanHistory::MaxMinutes + 10) * 60;
    expectOnlyZerosBefore("");

    history.OnAnswered(Address, 0);
    uptimeClock.SecondsSinceStart += 60;
    expectOnlyZerosBefore("1\n");
}

void ScanHistory_Modules_HaveTheirOwnCounts()
{
    // Arrange
    ScanHistory history(uptimeClock);

    // Act: in two different hours, and without waiting for the last minute to end
    history.OnAnswered(OtherAddress, 0);
    history.OnAnswered(Address, 2);
    history.OnNotAnswered(Address);
    uptimeClock.SecondsSinceStart += 60 * 60;
    history.OnAnswered(Address, 1);

    // Assert
    ExpectModules("11,3,3,1\n13,1,0,0\n", history);
}

void ScanHistory_ModuleStopsAnswering_HasNoLineOnceItsFailuresAreForgotten()
{
    // Arrange
    ScanHistory history(uptimeClock);
    history.OnAnswered(Address, 0);

    // Act & Assert
    for (int i = 0; i < 20; i++)
        history.OnNotAnswered(Address);
    ExpectModules("11,6,0,5\n", history);

    uptimeClock.SecondsSinceStart += ScanHistory::MaxHours * 60 * 60;
    history.OnNotAnswered(Address);
    ExpectModules("", history);
}

void ScanHistory_AddressThatNeverAnswered_HasNoLine()
{
    // Arrange
    ScanHistory history(uptimeClock);

    // Act: like when detecting modules
    for (int address = 1; address < 128; address++)
        history.OnNotAnswered(address);

    // Assert
    ExpectModules("", history);
}

void ScanHistory_ModuleCounts_AreForgottenAfterADay()
{
    // Arrange
    ScanHistory history(uptimeClock);
    history.OnAnswered(Address, 2);

    // Act & Assert: the hour of the first scan is the oldest one that counts, and then no longer
    for (size_t hour = 1; hour < ScanHistory::MaxHours; hour++)
    {
        uptimeClock.SecondsSinceStart += 60 * 60;
        history.OnAnswered(Address, 0);
    }
    ExpectModules("11,24,2,0\n", history);

    uptimeClock.SecondsSinceStart += 60 * 60;
    history.OnAnswered(Address, 0);
    ExpectModules("11,24,0,0\n", history);

    // The slots are used again by now
    uptimeClock.SecondsSinceStart += 60 * 60;
    history.OnAnswered(Address, 1);
    ExpectModules("11,24,1,0\n", history);
}

void ScanHistory_NoScansForMoreThanADay_ForgetsTheModules()
{
    // Arrange
    ScanHistory history(uptimeClock);
    history.OnAnswered(Address, 2);

    // Act & Assert
    uptimeClock.SecondsSinceStart += (ScanHistory::MaxHours + 5) * 60 * 60;
    ExpectModules("", history);

    history.OnAnswered(OtherAddress, 0);
    ExpectModules("13,1,0,0\n", history);
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(ScanHistory_FirstMinuteNotOver_IsEmpty);
    RUN_TEST(ScanHistory_FinishedMinutes_AreListedOldestFirst);
    RUN_TEST(ScanHistory_MinutesWithoutScans_AreListedToo);
    RUN_TEST(ScanHistory_ModuleStopsAnswering_CountsOnlyItsFirstFailures);
    RUN_TEST(ScanHistory_ModuleAnswersAgain_CountsItsFailuresAgain);
    RUN_TEST(ScanHistory_AddressThatNeverAnswered_HasNoFailures);
    RUN_TEST(ScanHistory_MoreThanADay_ForgetsTheOldestMinutes);
    RUN_TEST(ScanHistory_NoScansForMoreThanADay_ForgetsTheMinutesBefore);
    RUN_TEST(ScanHistory_Modules_HaveTheirOwnCounts);
    RUN_TEST(ScanHistory_ModuleStopsAnswering_HasNoLineOnceItsFailuresAreForgotten);
    RUN_TEST(ScanHistory_AddressThatNeverAnswered_HasNoLine);
    RUN_TEST(ScanHistory_ModuleCounts_AreForgottenAfterADay);
    RUN_TEST(ScanHistory_NoScansForMoreThanADay_ForgetsTheModules);

    return UNITY_END();
}
