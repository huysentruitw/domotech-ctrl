#include <unity.h>

#include <IrCodeLearner.h>
#include <Modules/PushButtonIrModule.h>
#include <Modules/PushButtonModule.h>

#include <memory>
#include <string>
#include "../../Mocks/MockBus.h"
#include "../../Mocks/MockStorage.h"

namespace
{
    struct Fixture
    {
        MockBus Bus;
        MockStorage Storage;
        IrCodeCollection Codes { Storage, "codes.ini" };
        std::shared_ptr<PushButtonIrModule> Module = std::make_shared<PushButtonIrModule>(Bus, Codes, 9);
        IrCodeLearner Learner { Codes };

        IrCodeResult Learn(std::optional<uint8_t> number = std::nullopt) { return Learner.Learn(Module, number); }

        void AddTwoCodes()
        {
            Codes.Set(1, *IrCode::TryParse("F8111"));
            Codes.Set(2, *IrCode::TryParse("F8333"));
        }

        int Find(std::string_view code) const { return Codes.FindMatch(*IrCode::TryParse(code)).value_or(0); }

        // `first` holds the first 4 lengths, in reverse, and `last` the only one after that
        void Receive(uint16_t first, uint16_t last) { ReceiveOn(*Module, first, last); }
        void ReceiveOn(PushButtonIrModule& module, uint16_t first, uint16_t last)
        {
            for (const uint16_t data : { (uint16_t)0x1000, first, last, (uint16_t)0 })
                Bus.QueueResponse({ .Success = true, .RespondedWithTypeAndData = true, .Data = data });
            module.Process();
        }

        void Release()
        {
            Bus.QueueResponse({ .Success = true, .RespondedWithTypeAndData = true, .Data = 0 });
            Module->Process();
        }
    };
}

void setUp(void)
{
}

void tearDown(void)
{
}

void IrCodeLearner_Learn_AddsTheCodeThatIsReceived()
{
    // Arrange
    Fixture fixture;
    TEST_ASSERT_EQUAL(IrCodeStatus::WaitingForCode, fixture.Learn().Status);
    TEST_ASSERT_EQUAL(IrCodeStatus::WaitingForCode, fixture.Learn().Status);
    fixture.Receive(0x118F, 1);

    // Act
    const auto result = fixture.Learn();

    // Assert
    TEST_ASSERT_EQUAL(IrCodeStatus::NoError, result.Status);
    TEST_ASSERT_EQUAL(1, result.Number);
    TEST_ASSERT_EQUAL(1, fixture.Find("F8111"));

    // The next one waits for a new code
    TEST_ASSERT_EQUAL(IrCodeStatus::WaitingForCode, fixture.Learn().Status);
}

void IrCodeLearner_Learn_WorksOnEveryModule()
{
    // Arrange
    Fixture fixture;
    PushButtonIrModule other(fixture.Bus, fixture.Codes, 10);
    fixture.Learn();
    fixture.Receive(0x118F, 1);
    fixture.Learn();
    fixture.Release();

    // Act
    fixture.ReceiveOn(other, 0x118F, 1);

    // Assert
    const auto output = PushButtonIrModule::GetIrCodeOutput(1);
    TEST_ASSERT_TRUE(other.GetPin(PinDirection::Output, output).lock()->GetStateAs<DigitalValue>());
    TEST_ASSERT_FALSE(fixture.Module->GetPin(PinDirection::Output, output).lock()->GetStateAs<DigitalValue>());
}

void IrCodeLearner_Learn_AlreadyLearned_Fails()
{
    Fixture fixture;
    fixture.AddTwoCodes();
    fixture.Learn();
    fixture.Receive(0x338F, 3);

    const auto result = fixture.Learn();

    TEST_ASSERT_EQUAL(IrCodeStatus::AlreadyLearned, result.Status);
    TEST_ASSERT_EQUAL(2, result.Number);
    TEST_ASSERT_FALSE(fixture.Codes.Contains(3));
}

void IrCodeLearner_Learn_WithNumber_ReplacesItsCode()
{
    Fixture fixture;
    fixture.AddTwoCodes();
    fixture.Learn(1);
    fixture.Receive(0x668F, 6);

    const auto result = fixture.Learn(1);

    TEST_ASSERT_EQUAL(IrCodeStatus::NoError, result.Status);
    TEST_ASSERT_EQUAL(1, result.Number);
    TEST_ASSERT_EQUAL(1, fixture.Find("F8666"));
    TEST_ASSERT_EQUAL(2, fixture.Find("F8333"));
    TEST_ASSERT_EQUAL(0, fixture.Find("F8111"));

    // Also by the same key
    fixture.Release();
    fixture.Learn(2);
    fixture.Receive(0x338F, 3);
    TEST_ASSERT_EQUAL(IrCodeStatus::NoError, fixture.Learn(2).Status);
}

void IrCodeLearner_Learn_SaveFails_ChangesNothing()
{
    Fixture fixture;
    fixture.Learn();
    fixture.Receive(0x118F, 1);
    fixture.Storage.FailWrites = true;

    TEST_ASSERT_EQUAL(IrCodeStatus::FailedToStoreCodes, fixture.Learn().Status);
    TEST_ASSERT_FALSE(fixture.Codes.Contains(1));
    TEST_ASSERT_FALSE(fixture.Module->GetCapturedCode().has_value());
}

void IrCodeLearner_Learn_Impossible_Fails()
{
    Fixture fixture;
    fixture.AddTwoCodes();

    TEST_ASSERT_EQUAL(IrCodeStatus::NoIrReceiver, fixture.Learner.Learn(std::make_shared<PushButtonModule>(fixture.Bus, 3, 8)).Status);
    TEST_ASSERT_EQUAL(IrCodeStatus::UnknownCode, fixture.Learn(0).Status);
    TEST_ASSERT_EQUAL(IrCodeStatus::UnknownCode, fixture.Learn(3).Status);

    for (uint8_t number = 1; number <= IIrCodeMatcher::MaxCodes; number++)
        fixture.Codes.Set(number, *IrCode::TryParse("F8111"));
    TEST_ASSERT_EQUAL(IrCodeStatus::TooManyCodes, fixture.Learn().Status);
    TEST_ASSERT_EQUAL(IrCodeStatus::WaitingForCode, fixture.Learn(3).Status);
}

void IrCodeLearner_Learn_Fails_StopsLearning()
{
    Fixture fixture;
    fixture.Learn();

    TEST_ASSERT_EQUAL(IrCodeStatus::UnknownCode, fixture.Learn(5).Status);

    fixture.Receive(0x118F, 1);
    TEST_ASSERT_FALSE(fixture.Module->GetCapturedCode().has_value());
}

void IrCodeLearner_Learn_NotAskedAgainInTime_StopsLearning()
{
    Fixture fixture;
    fixture.Learn();
    fixture.Receive(0x118F, 1);

    for (int i = 0; i < 49; i++)
        fixture.Learner.Every100Ms();
    TEST_ASSERT_TRUE(fixture.Module->GetCapturedCode().has_value());

    fixture.Learner.Every100Ms();
    TEST_ASSERT_FALSE(fixture.Module->GetCapturedCode().has_value());
    TEST_ASSERT_EQUAL(IrCodeStatus::WaitingForCode, fixture.Learn().Status);
}

void IrCodeLearner_Learn_OtherModule_StopsTheFirst()
{
    Fixture fixture;
    fixture.Learn();
    fixture.Receive(0x118F, 1);

    fixture.Learner.Learn(std::make_shared<PushButtonIrModule>(fixture.Bus, fixture.Codes, 10));

    TEST_ASSERT_FALSE(fixture.Module->GetCapturedCode().has_value());
}

void IrCodeLearner_LearningModuleIsForgotten_DoesNotKeepIt()
{
    Fixture fixture;
    fixture.Learn();
    const std::weak_ptr<Module> module = fixture.Module;

    fixture.Module.reset();

    TEST_ASSERT_TRUE(module.expired());
    for (int i = 0; i < 50; i++)
        fixture.Learner.Every100Ms();
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(IrCodeLearner_Learn_AddsTheCodeThatIsReceived);
    RUN_TEST(IrCodeLearner_Learn_WorksOnEveryModule);
    RUN_TEST(IrCodeLearner_Learn_AlreadyLearned_Fails);
    RUN_TEST(IrCodeLearner_Learn_WithNumber_ReplacesItsCode);
    RUN_TEST(IrCodeLearner_Learn_SaveFails_ChangesNothing);
    RUN_TEST(IrCodeLearner_Learn_Impossible_Fails);
    RUN_TEST(IrCodeLearner_Learn_Fails_StopsLearning);
    RUN_TEST(IrCodeLearner_Learn_NotAskedAgainInTime_StopsLearning);
    RUN_TEST(IrCodeLearner_Learn_OtherModule_StopsTheFirst);
    RUN_TEST(IrCodeLearner_LearningModuleIsForgotten_DoesNotKeepIt);

    return UNITY_END();
}
