#include <unity.h>

#include <ModuleCollection.h>
#include <ModuleFactory.h>
#include <Modules/PushButtonIrModule.h>
#include <PinFactory.h>
#include <RemoteKeyLearner.h>

#include <string>
#include "../../Mocks/MockBus.h"
#include "../../Mocks/MockStorage.h"

namespace
{
    constexpr uint8_t RemoteAddress = 9;
    constexpr char RemoteModule[] = "[Module]\nType=PushButtonWithIr\nAddress=9\nInitialData=0000\n";
    constexpr char TwoRemoteKeys[] = "[Module]\nType=PushButtonWithIr\nAddress=9\nInitialData=0000\nRemoteKey.6=F8111\nRemoteKey.7=F8333\nOutput.6=Volume up\n";

    struct RemoteFixture
    {
        MockBus Bus;
        MockStorage Storage;
        ModuleCollection Collection { Storage, "modules.ini" };
        RemoteKeyLearner Learner { Collection };

        explicit RemoteFixture(std::string_view fileContent)
        {
            Storage.AddTestFile("modules.ini", std::string(fileContent));
            Collection.LoadFromFile([&](ModuleType type, uint8_t address, uint16_t initialData) { return ModuleFactory::CreateModule(Bus, type, address, initialData); });
        }

        PushButtonIrModule& Module() const { return *PushButtonIrModule::TryCast(Collection.TryGetModuleByAddress(RemoteAddress).get()); }
        size_t OutputCount() const { return Module().GetPinCount(PinDirection::Output); }
        std::string PinName(size_t output) const { return std::string(Module().GetPin(PinDirection::Output, output).lock()->GetName()); }

        std::string File()
        {
            std::string content;
            Storage.ReadFileInChunks("modules.ini", [&](const char* chunk, size_t size) { content.append(chunk, size); return true; });
            return content;
        }

        // `first` holds the first 4 lengths, in reverse, and `last` the only one after that
        void Receive(uint16_t first, uint16_t last)
        {
            for (const uint16_t data : { (uint16_t)0x1000, first, last, (uint16_t)0, (uint16_t)0 })
                Bus.QueueResponse({ .Success = true, .RespondedWithTypeAndData = true, .Data = data });
            Module().Process();
            Module().Process();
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
    RemoteFixture fixture(RemoteModule);
    TEST_ASSERT_EQUAL(RemoteKeyStatus::WaitingForKey, fixture.Learner.Learn(RemoteAddress).Status);
    TEST_ASSERT_EQUAL(RemoteKeyStatus::WaitingForKey, fixture.Learner.Learn(RemoteAddress).Status);
    fixture.Receive(0x118F, 1);

    // Act
    const auto result = fixture.Learner.Learn(RemoteAddress);

    // Assert
    TEST_ASSERT_EQUAL(RemoteKeyStatus::NoError, result.Status);
    TEST_ASSERT_EQUAL(6, result.Output);
    TEST_ASSERT_EQUAL(7, fixture.OutputCount());
    TEST_ASSERT_EQUAL_STRING((std::string(RemoteModule) + "RemoteKey.6=F8111\n").c_str(), fixture.File().c_str());

    // The next one waits for a new key
    TEST_ASSERT_EQUAL(RemoteKeyStatus::WaitingForKey, fixture.Learner.Learn(RemoteAddress).Status);
}

void RemoteKeyLearner_Learn_AlreadyLearned_Fails()
{
    RemoteFixture fixture(TwoRemoteKeys);
    fixture.Learner.Learn(RemoteAddress);
    fixture.Receive(0x338F, 3);

    const auto result = fixture.Learner.Learn(RemoteAddress);

    TEST_ASSERT_EQUAL(RemoteKeyStatus::AlreadyLearned, result.Status);
    TEST_ASSERT_EQUAL(7, result.Output);
    TEST_ASSERT_EQUAL(8, fixture.OutputCount());
}

void RemoteKeyLearner_Learn_WithOutput_ReplacesItsKey()
{
    RemoteFixture fixture(TwoRemoteKeys);
    fixture.Learner.Learn(RemoteAddress, 6);
    fixture.Receive(0x668F, 6);

    const auto result = fixture.Learner.Learn(RemoteAddress, 6);

    TEST_ASSERT_EQUAL(RemoteKeyStatus::NoError, result.Status);
    TEST_ASSERT_EQUAL(6, result.Output);
    TEST_ASSERT_EQUAL_STRING("[Module]\nType=PushButtonWithIr\nAddress=9\nInitialData=0000\nRemoteKey.6=F8666\nRemoteKey.7=F8333\nOutput.6=Volume up\n", fixture.File().c_str());
}

void RemoteKeyLearner_Learn_SaveFails_ChangesNothing()
{
    RemoteFixture fixture(RemoteModule);
    fixture.Learner.Learn(RemoteAddress);
    fixture.Receive(0x118F, 1);
    fixture.Storage.FailWrites = true;

    TEST_ASSERT_EQUAL(RemoteKeyStatus::FailedToStoreModules, fixture.Learner.Learn(RemoteAddress).Status);
    TEST_ASSERT_EQUAL(6, fixture.OutputCount());
}

void RemoteKeyLearner_Learn_Impossible_Fails()
{
    RemoteFixture fixture(std::string(TwoRemoteKeys) + "\n[Module]\nType=PushButton\nAddress=3\nInitialData=8000\n");

    TEST_ASSERT_EQUAL(RemoteKeyStatus::UnknownModule, fixture.Learner.Learn(1).Status);
    TEST_ASSERT_EQUAL(RemoteKeyStatus::NoIrReceiver, fixture.Learner.Learn(3).Status);
    TEST_ASSERT_EQUAL(RemoteKeyStatus::OutputOutOfRange, fixture.Learner.Learn(RemoteAddress, 5).Status);
    TEST_ASSERT_EQUAL(RemoteKeyStatus::OutputOutOfRange, fixture.Learner.Learn(RemoteAddress, 8).Status);

    for (uint8_t output = 6; output < 6 + PushButtonIrModule::MaxRemoteKeys; output++)
        fixture.Module().SetRemoteKey(output, IrCode::TryParse("F8111"));
    TEST_ASSERT_EQUAL(RemoteKeyStatus::TooManyKeys, fixture.Learner.Learn(RemoteAddress).Status);
}

void RemoteKeyLearner_Learn_NotAskedAgainInTime_StopsLearning()
{
    RemoteFixture fixture(RemoteModule);
    fixture.Learner.Learn(RemoteAddress);
    fixture.Receive(0x118F, 1);

    for (int i = 0; i < 49; i++)
        fixture.Learner.Every100Ms();
    TEST_ASSERT_TRUE(fixture.Module().GetCapturedCode().has_value());

    fixture.Learner.Every100Ms();
    TEST_ASSERT_FALSE(fixture.Module().GetCapturedCode().has_value());
    TEST_ASSERT_EQUAL(RemoteKeyStatus::WaitingForKey, fixture.Learner.Learn(RemoteAddress).Status);
}

void RemoteKeyLearner_Learn_OtherModule_StopsTheFirst()
{
    RemoteFixture fixture(std::string(RemoteModule) + "\n[Module]\nType=PushButtonWithIr\nAddress=10\nInitialData=0000\n");
    fixture.Learner.Learn(RemoteAddress);
    fixture.Receive(0x118F, 1);

    fixture.Learner.Learn(10);

    TEST_ASSERT_FALSE(fixture.Module().GetCapturedCode().has_value());
}

void RemoteKeyLearner_Forget_KeepsTheOutputOfTheOthers()
{
    RemoteFixture fixture(TwoRemoteKeys);

    TEST_ASSERT_EQUAL(RemoteKeyStatus::NoError, fixture.Learner.Forget(RemoteAddress, 6));
    TEST_ASSERT_EQUAL_STRING((std::string(RemoteModule) + "RemoteKey.6=\nRemoteKey.7=F8333\n").c_str(), fixture.File().c_str());

    TEST_ASSERT_EQUAL(RemoteKeyStatus::NoError, fixture.Learner.Forget(RemoteAddress, 7));
    TEST_ASSERT_EQUAL_STRING(RemoteModule, fixture.File().c_str());
    TEST_ASSERT_EQUAL(6, fixture.OutputCount());
}

void RemoteKeyLearner_Forget_StillConnected_Fails()
{
    RemoteFixture fixture(TwoRemoteKeys);
    const auto input = PinFactory::CreateInputPin<DigitalValue>();
    Pin::Connect(input, fixture.Module().GetPin(PinDirection::Output, 7));

    TEST_ASSERT_EQUAL(RemoteKeyStatus::StillConnected, fixture.Learner.Forget(RemoteAddress, 7));
    TEST_ASSERT_EQUAL(RemoteKeyStatus::OutputOutOfRange, fixture.Learner.Forget(RemoteAddress, 5));
    TEST_ASSERT_EQUAL_STRING(TwoRemoteKeys, fixture.File().c_str());
}

void RemoteKeyLearner_Forget_SaveFails_RestoresTheKey()
{
    RemoteFixture fixture(std::string(RemoteModule) + "RemoteKey.6=F8111\nOutput.6=Volume up\n");
    fixture.Storage.FailWrites = true;

    TEST_ASSERT_EQUAL(RemoteKeyStatus::FailedToStoreModules, fixture.Learner.Forget(RemoteAddress, 6));
    TEST_ASSERT_EQUAL_STRING("F8111", fixture.Module().GetRemoteKey(6)->Format().c_str());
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
    RUN_TEST(RemoteKeyLearner_Learn_NotAskedAgainInTime_StopsLearning);
    RUN_TEST(RemoteKeyLearner_Learn_OtherModule_StopsTheFirst);
    RUN_TEST(RemoteKeyLearner_Forget_KeepsTheOutputOfTheOthers);
    RUN_TEST(RemoteKeyLearner_Forget_StillConnected_Fails);
    RUN_TEST(RemoteKeyLearner_Forget_SaveFails_RestoresTheKey);

    return UNITY_END();
}
