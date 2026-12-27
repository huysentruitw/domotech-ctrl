#include <unity.h>

#include <Modules/PushButtonIrModule.h>
#include <Modules/PushButtonModule.h>
#include <PinFactory.h>
#include <RemoteKeyLearner.h>

#include <memory>
#include <string>
#include "../../Mocks/MockBus.h"

namespace
{
    struct Fixture
    {
        MockBus Bus;
        std::shared_ptr<PushButtonIrModule> Module = std::make_shared<PushButtonIrModule>(Bus, 9);
        RemoteKeyLearner Learner;
        bool FailSaves = false;
        int NumberOfSaves = 0;

        RemoteKeyResult Learn(std::optional<uint8_t> output = std::nullopt) { return LearnOn(Module, output); }
        RemoteKeyResult LearnOn(const std::shared_ptr<::Module>& module, std::optional<uint8_t> output = std::nullopt)
        {
            return Learner.Learn(module, output, [&] { return Save(); });
        }

        RemoteKeyStatus Forget(uint8_t output) { return Learner.Forget(*Module, output, [&] { return Save(); }); }

        // Two keys: F8111 at output 6, named "Volume up", and F8333 at output 7
        void AddTwoKeys()
        {
            Module->SetRemoteKey(6, IrCode::TryParse("F8111"));
            Module->SetRemoteKey(7, IrCode::TryParse("F8333"));
            Module->GetPin(PinDirection::Output, 6).lock()->SetName("Volume up");
        }

        size_t OutputCount() const { return Module->GetPinCount(PinDirection::Output); }
        std::string PinName(size_t output) const { return std::string(Module->GetPin(PinDirection::Output, output).lock()->GetName()); }
        std::string Key(uint8_t output) const
        {
            const auto& code = Module->GetRemoteKeys().at(output - PushButtonIrModule::NumberOfButtons);
            return code ? code->Format() : "none";
        }

        // `first` holds the first 4 lengths, in reverse, and `last` the only one after that
        void Receive(uint16_t first, uint16_t last)
        {
            for (const uint16_t data : { (uint16_t)0x1000, first, last, (uint16_t)0, (uint16_t)0 })
                Bus.QueueResponse({ .Success = true, .RespondedWithTypeAndData = true, .Data = data });
            Module->Process();
            Module->Process();
        }

    private:
        bool Save()
        {
            NumberOfSaves++;
            return !FailSaves;
        }
    };
}

void setUp(void)
{
}

void tearDown(void)
{
}

void RemoteKeyLearner_Learn_StoresTheKeyThatIsPressed()
{
    // Arrange
    Fixture fixture;
    TEST_ASSERT_EQUAL(RemoteKeyStatus::WaitingForKey, fixture.Learn().Status);
    TEST_ASSERT_EQUAL(RemoteKeyStatus::WaitingForKey, fixture.Learn().Status);
    fixture.Receive(0x118F, 1);

    // Act
    const auto result = fixture.Learn();

    // Assert
    TEST_ASSERT_EQUAL(RemoteKeyStatus::NoError, result.Status);
    TEST_ASSERT_EQUAL(6, result.Output);
    TEST_ASSERT_EQUAL(7, fixture.OutputCount());
    TEST_ASSERT_EQUAL_STRING("F8111", fixture.Key(6).c_str());
    TEST_ASSERT_EQUAL(1, fixture.NumberOfSaves);

    // The next one waits for a new key
    TEST_ASSERT_EQUAL(RemoteKeyStatus::WaitingForKey, fixture.Learn().Status);
}

void RemoteKeyLearner_Learn_AlreadyLearned_Fails()
{
    Fixture fixture;
    fixture.AddTwoKeys();
    fixture.Learn();
    fixture.Receive(0x338F, 3);

    const auto result = fixture.Learn();

    TEST_ASSERT_EQUAL(RemoteKeyStatus::AlreadyLearned, result.Status);
    TEST_ASSERT_EQUAL(7, result.Output);
    TEST_ASSERT_EQUAL(8, fixture.OutputCount());
    TEST_ASSERT_EQUAL(0, fixture.NumberOfSaves);
}

void RemoteKeyLearner_Learn_WithOutput_ReplacesItsKey()
{
    Fixture fixture;
    fixture.AddTwoKeys();
    fixture.Learn(6);
    fixture.Receive(0x668F, 6);

    const auto result = fixture.Learn(6);

    TEST_ASSERT_EQUAL(RemoteKeyStatus::NoError, result.Status);
    TEST_ASSERT_EQUAL(6, result.Output);
    TEST_ASSERT_EQUAL_STRING("F8666", fixture.Key(6).c_str());
    TEST_ASSERT_EQUAL_STRING("F8333", fixture.Key(7).c_str());
    TEST_ASSERT_EQUAL_STRING("Volume up", fixture.PinName(6).c_str());
}

void RemoteKeyLearner_Learn_SaveFails_ChangesNothing()
{
    Fixture fixture;
    fixture.FailSaves = true;

    // A new key
    fixture.Learn();
    fixture.Receive(0x118F, 1);
    TEST_ASSERT_EQUAL(RemoteKeyStatus::FailedToStoreModules, fixture.Learn().Status);
    TEST_ASSERT_EQUAL(6, fixture.OutputCount());

    // One that replaces another
    fixture.AddTwoKeys();
    fixture.Learn(6);
    fixture.Receive(0x668F, 6);
    TEST_ASSERT_EQUAL(RemoteKeyStatus::FailedToStoreModules, fixture.Learn(6).Status);
    TEST_ASSERT_EQUAL_STRING("F8111", fixture.Key(6).c_str());
}

void RemoteKeyLearner_Learn_Impossible_Fails()
{
    Fixture fixture;
    fixture.AddTwoKeys();

    TEST_ASSERT_EQUAL(RemoteKeyStatus::NoIrReceiver, fixture.LearnOn(std::make_shared<PushButtonModule>(fixture.Bus, 3, 8)).Status);
    TEST_ASSERT_EQUAL(RemoteKeyStatus::OutputOutOfRange, fixture.Learn(5).Status);
    TEST_ASSERT_EQUAL(RemoteKeyStatus::OutputOutOfRange, fixture.Learn(8).Status);

    for (uint8_t output = 6; output < 6 + PushButtonIrModule::MaxRemoteKeys; output++)
        fixture.Module->SetRemoteKey(output, IrCode::TryParse("F8111"));
    TEST_ASSERT_EQUAL(RemoteKeyStatus::TooManyKeys, fixture.Learn().Status);
}

void RemoteKeyLearner_Learn_Fails_StopsLearning()
{
    Fixture fixture;
    fixture.Learn();

    TEST_ASSERT_EQUAL(RemoteKeyStatus::OutputOutOfRange, fixture.Learn(5).Status);

    fixture.Receive(0x118F, 1);
    TEST_ASSERT_FALSE(fixture.Module->GetCapturedCode().has_value());
}

void RemoteKeyLearner_Learn_NotAskedAgainInTime_StopsLearning()
{
    Fixture fixture;
    fixture.Learn();
    fixture.Receive(0x118F, 1);

    for (int i = 0; i < 49; i++)
        fixture.Learner.Every100Ms();
    TEST_ASSERT_TRUE(fixture.Module->GetCapturedCode().has_value());

    fixture.Learner.Every100Ms();
    TEST_ASSERT_FALSE(fixture.Module->GetCapturedCode().has_value());
    TEST_ASSERT_EQUAL(RemoteKeyStatus::WaitingForKey, fixture.Learn().Status);
}

void RemoteKeyLearner_Learn_OtherModule_StopsTheFirst()
{
    Fixture fixture;
    fixture.Learn();
    fixture.Receive(0x118F, 1);

    fixture.LearnOn(std::make_shared<PushButtonIrModule>(fixture.Bus, 10));

    TEST_ASSERT_FALSE(fixture.Module->GetCapturedCode().has_value());
}

void RemoteKeyLearner_LearningModuleIsForgotten_DoesNotKeepIt()
{
    Fixture fixture;
    fixture.Learn();
    const std::weak_ptr<Module> module = fixture.Module;

    fixture.Module.reset();

    TEST_ASSERT_TRUE(module.expired());
    for (int i = 0; i < 50; i++)
        fixture.Learner.Every100Ms();
}

void RemoteKeyLearner_Forget_KeepsTheOutputOfTheOthers()
{
    Fixture fixture;
    fixture.AddTwoKeys();

    TEST_ASSERT_EQUAL(RemoteKeyStatus::NoError, fixture.Forget(6));
    TEST_ASSERT_EQUAL_STRING("none", fixture.Key(6).c_str());
    TEST_ASSERT_EQUAL_STRING("", fixture.PinName(6).c_str());
    TEST_ASSERT_EQUAL_STRING("F8333", fixture.Key(7).c_str());

    TEST_ASSERT_EQUAL(RemoteKeyStatus::NoError, fixture.Forget(7));
    TEST_ASSERT_EQUAL(6, fixture.OutputCount());
    TEST_ASSERT_EQUAL(2, fixture.NumberOfSaves);
}

void RemoteKeyLearner_Learn_AfterForget_UsesTheFreeOutput()
{
    Fixture fixture;
    fixture.AddTwoKeys();
    fixture.Forget(6);
    fixture.Learn();
    fixture.Receive(0x668F, 6);

    TEST_ASSERT_EQUAL(6, fixture.Learn().Output);
    TEST_ASSERT_EQUAL_STRING("F8666", fixture.Key(6).c_str());
    TEST_ASSERT_EQUAL_STRING("F8333", fixture.Key(7).c_str());
}

void RemoteKeyLearner_Forget_Impossible_Fails()
{
    Fixture fixture;
    fixture.AddTwoKeys();
    const auto input = PinFactory::CreateInputPin<DigitalValue>();
    Pin::Connect(input, fixture.Module->GetPin(PinDirection::Output, 7));

    TEST_ASSERT_EQUAL(RemoteKeyStatus::StillConnected, fixture.Forget(7));
    TEST_ASSERT_EQUAL(RemoteKeyStatus::OutputOutOfRange, fixture.Forget(5));
    TEST_ASSERT_EQUAL_STRING("F8333", fixture.Key(7).c_str());
    TEST_ASSERT_EQUAL(0, fixture.NumberOfSaves);

    PushButtonModule otherModule(fixture.Bus, 3, 8);
    TEST_ASSERT_EQUAL(RemoteKeyStatus::NoIrReceiver, fixture.Learner.Forget(otherModule, 7, [] { return true; }));
}

void RemoteKeyLearner_Forget_SaveFails_RestoresTheKey()
{
    Fixture fixture;
    fixture.Module->SetRemoteKey(6, IrCode::TryParse("F8111"));
    fixture.Module->GetPin(PinDirection::Output, 6).lock()->SetName("Volume up");
    fixture.FailSaves = true;

    TEST_ASSERT_EQUAL(RemoteKeyStatus::FailedToStoreModules, fixture.Forget(6));
    TEST_ASSERT_EQUAL_STRING("F8111", fixture.Key(6).c_str());
    TEST_ASSERT_EQUAL_STRING("Volume up", fixture.PinName(6).c_str());
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(RemoteKeyLearner_Learn_StoresTheKeyThatIsPressed);
    RUN_TEST(RemoteKeyLearner_Learn_AlreadyLearned_Fails);
    RUN_TEST(RemoteKeyLearner_Learn_WithOutput_ReplacesItsKey);
    RUN_TEST(RemoteKeyLearner_Learn_SaveFails_ChangesNothing);
    RUN_TEST(RemoteKeyLearner_Learn_Impossible_Fails);
    RUN_TEST(RemoteKeyLearner_Learn_Fails_StopsLearning);
    RUN_TEST(RemoteKeyLearner_Learn_NotAskedAgainInTime_StopsLearning);
    RUN_TEST(RemoteKeyLearner_Learn_OtherModule_StopsTheFirst);
    RUN_TEST(RemoteKeyLearner_LearningModuleIsForgotten_DoesNotKeepIt);
    RUN_TEST(RemoteKeyLearner_Forget_KeepsTheOutputOfTheOthers);
    RUN_TEST(RemoteKeyLearner_Learn_AfterForget_UsesTheFreeOutput);
    RUN_TEST(RemoteKeyLearner_Forget_Impossible_Fails);
    RUN_TEST(RemoteKeyLearner_Forget_SaveFails_RestoresTheKey);

    return UNITY_END();
}
