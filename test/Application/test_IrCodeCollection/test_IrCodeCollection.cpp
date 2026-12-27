#include <unity.h>

#include <IrCodeCollection.h>

#include <string>
#include "../../Mocks/MockStorage.h"

namespace
{
    constexpr char FileName[] = "codes.ini";
    constexpr char TwoCodes[] = "[IrCode]\nNumber=1\nName=Volume up\nCode=F8111\n\n[IrCode]\nNumber=3\nCode=F8333\n";

    std::string ReadFile(MockStorage& storage)
    {
        std::string content;
        storage.ReadFileInChunks(FileName, [&](const char* chunk, size_t size) { content.append(chunk, size); return true; });
        return content;
    }

    IrCode Code(std::string_view text) { return *IrCode::TryParse(text); }

    struct Fixture
    {
        MockStorage Storage;
        IrCodeCollection Codes { Storage, FileName };

        explicit Fixture(std::string_view content = TwoCodes)
        {
            Storage.AddTestFile(FileName, content);
            TEST_ASSERT_TRUE(Codes.LoadFromFile());
        }

        int Find(std::string_view code) const { return Codes.FindMatch(Code(code)).value_or(0); }
    };
}

void setUp(void)
{
}

void tearDown(void)
{
}

void IrCodeCollection_NoFile_IsEmpty()
{
    MockStorage storage;
    IrCodeCollection codes(storage, FileName);

    TEST_ASSERT_FALSE(codes.LoadFromFile());
    TEST_ASSERT_FALSE(codes.Contains(1));
    TEST_ASSERT_FALSE(codes.CanMatch(IrCode()));
    TEST_ASSERT_EQUAL(1, *codes.FindFreeNumber());
}

void IrCodeCollection_FindMatch_ReturnsTheNumber()
{
    Fixture fixture;

    TEST_ASSERT_EQUAL(1, fixture.Find("F8111"));
    TEST_ASSERT_EQUAL(3, fixture.Find("F8333"));
    TEST_ASSERT_EQUAL(3, fixture.Find("E7334")); // The lengths vary a little
    TEST_ASSERT_EQUAL(0, fixture.Find("F8666"));
    TEST_ASSERT_EQUAL(0, fixture.Find("F833"));
}

void IrCodeCollection_CanMatch_ChecksTheStart()
{
    Fixture fixture;

    TEST_ASSERT_TRUE(fixture.Codes.CanMatch(IrCode()));
    TEST_ASSERT_TRUE(fixture.Codes.CanMatch(Code("F83")));
    TEST_ASSERT_FALSE(fixture.Codes.CanMatch(Code("F86")));
}

void IrCodeCollection_LoadFromFile_SkipsWhatItCannotUse()
{
    Fixture fixture(
        "[Other]\nNumber=9\nCode=F8111\n"
        "[IrCode]\nCode=F8111\n"
        "[IrCode]\nNumber=0\nCode=F8111\n"
        "[IrCode]\nNumber=21\nCode=F8111\n"
        "[IrCode]\nNumber=257\nCode=F8111\n"
        "[IrCode]\nNumber=2\nCode=damaged\n"
        "[IrCode]\nNumber=4\n"
        "[IrCode]\nCode=F8333\nFuture=1\nName=a,b\nNumber=20");

    for (int number = 0; number <= 255; number++)
        TEST_ASSERT_EQUAL(number == 20, fixture.Codes.Contains(number));

    TEST_ASSERT_TRUE(fixture.Codes.Set(1, Code("F8111")));
    TEST_ASSERT_EQUAL_STRING("[IrCode]\nNumber=1\nCode=F8111\n\n[IrCode]\nNumber=20\nCode=F8333\n", ReadFile(fixture.Storage).c_str());
}

void IrCodeCollection_Set_AddsAndReplaces()
{
    Fixture fixture;

    TEST_ASSERT_EQUAL(2, *fixture.Codes.FindFreeNumber());
    TEST_ASSERT_TRUE(fixture.Codes.Set(2, Code("F8666")));
    TEST_ASSERT_TRUE(fixture.Codes.Set(1, Code("F8999"))); // Keeps its name

    TEST_ASSERT_EQUAL(4, *fixture.Codes.FindFreeNumber());
    TEST_ASSERT_EQUAL(0, fixture.Find("F8111"));
    TEST_ASSERT_EQUAL_STRING(
        "[IrCode]\nNumber=1\nName=Volume up\nCode=F8999\n\n[IrCode]\nNumber=2\nCode=F8666\n\n[IrCode]\nNumber=3\nCode=F8333\n",
        ReadFile(fixture.Storage).c_str());
}

void IrCodeCollection_Set_NumberOutOfRange_Fails()
{
    Fixture fixture;

    TEST_ASSERT_FALSE(fixture.Codes.Set(0, Code("F8666")));
    TEST_ASSERT_FALSE(fixture.Codes.Set(IIrCodeMatcher::MaxCodes + 1, Code("F8666")));
    TEST_ASSERT_TRUE(fixture.Codes.Set(IIrCodeMatcher::MaxCodes, Code("F8666")));
}

void IrCodeCollection_FindFreeNumber_Full_ReturnsNothing()
{
    Fixture fixture;
    for (uint8_t number = 1; number <= IIrCodeMatcher::MaxCodes; number++)
        fixture.Codes.Set(number, Code("F8111"));

    TEST_ASSERT_FALSE(fixture.Codes.FindFreeNumber().has_value());
}

void IrCodeCollection_Rename_ChangesOnlyTheName()
{
    Fixture fixture;

    TEST_ASSERT_TRUE(fixture.Codes.Rename(1, ""));
    TEST_ASSERT_TRUE(fixture.Codes.Rename(3, "Mute"));
    TEST_ASSERT_FALSE(fixture.Codes.Rename(2, "Unknown"));
    TEST_ASSERT_FALSE(fixture.Codes.Rename(3, "a,b"));

    TEST_ASSERT_EQUAL_STRING("[IrCode]\nNumber=1\nCode=F8111\n\n[IrCode]\nNumber=3\nName=Mute\nCode=F8333\n", ReadFile(fixture.Storage).c_str());
}

void IrCodeCollection_Remove_KeepsTheNumberOfTheOthers()
{
    Fixture fixture;

    TEST_ASSERT_TRUE(fixture.Codes.Remove(1));
    TEST_ASSERT_FALSE(fixture.Codes.Remove(1));

    TEST_ASSERT_EQUAL(0, fixture.Find("F8111"));
    TEST_ASSERT_EQUAL(3, fixture.Find("F8333"));
    TEST_ASSERT_EQUAL_STRING("[IrCode]\nNumber=3\nCode=F8333\n", ReadFile(fixture.Storage).c_str());
}

void IrCodeCollection_SaveFails_ChangesNothing()
{
    Fixture fixture;
    fixture.Storage.FailWrites = true;

    TEST_ASSERT_FALSE(fixture.Codes.Set(2, Code("F8666")));
    TEST_ASSERT_FALSE(fixture.Codes.Set(1, Code("F8666")));
    TEST_ASSERT_FALSE(fixture.Codes.Rename(1, "Other"));
    TEST_ASSERT_FALSE(fixture.Codes.Remove(3));

    fixture.Storage.FailWrites = false;
    TEST_ASSERT_TRUE(fixture.Codes.Rename(1, "Volume up"));
    TEST_ASSERT_EQUAL_STRING(TwoCodes, ReadFile(fixture.Storage).c_str());
}

void IrCodeCollection_Clear_RemovesCodesAndFile()
{
    Fixture fixture;

    fixture.Codes.Clear();

    TEST_ASSERT_FALSE(fixture.Codes.Contains(1));
    TEST_ASSERT_FALSE(fixture.Codes.LoadFromFile());
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(IrCodeCollection_NoFile_IsEmpty);
    RUN_TEST(IrCodeCollection_FindMatch_ReturnsTheNumber);
    RUN_TEST(IrCodeCollection_CanMatch_ChecksTheStart);
    RUN_TEST(IrCodeCollection_LoadFromFile_SkipsWhatItCannotUse);
    RUN_TEST(IrCodeCollection_Set_AddsAndReplaces);
    RUN_TEST(IrCodeCollection_Set_NumberOutOfRange_Fails);
    RUN_TEST(IrCodeCollection_FindFreeNumber_Full_ReturnsNothing);
    RUN_TEST(IrCodeCollection_Rename_ChangesOnlyTheName);
    RUN_TEST(IrCodeCollection_Remove_KeepsTheNumberOfTheOthers);
    RUN_TEST(IrCodeCollection_SaveFails_ChangesNothing);
    RUN_TEST(IrCodeCollection_Clear_RemovesCodesAndFile);

    return UNITY_END();
}
