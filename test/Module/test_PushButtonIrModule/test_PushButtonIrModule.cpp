#include <unity.h>
#include <algorithm>
#include <memory>
#include <string_view>

#include <ModuleFactory.h>
#include <Modules/PushButtonIrModule.h>
#include "../../Mocks/MockBus.h"

namespace
{
    constexpr uint8_t Address = 0x20;
    constexpr size_t NumberOfButtons = 6;
    constexpr uint16_t RequestStatus = 0x0000;
    constexpr uint16_t ClearIrCode = 0xFF1E;
    constexpr uint16_t AcceptIrCode = 0xFF1F;
    constexpr uint16_t IrCodeReceived = 0x1000;

    constexpr ScanResponse NothingChanged = { .Success = true };
    constexpr ScanResponse NoAnswer = { .Success = false };

    constexpr ScanResponse Status(uint16_t data)
    {
        return { .Success = true, .RespondedWithTypeAndData = true, .Data = data };
    }

    bool IsPressed(const Module& module, size_t index)
    {
        return module.GetPin(PinDirection::Output, index).lock()->GetStateAs<DigitalValue>();
    }

    void AssertNothingPressed(const Module& module)
    {
        for (size_t i = 0; i < NumberOfButtons; i++)
            TEST_ASSERT_FALSE(IsPressed(module, i));
    }

    constexpr uint8_t VolumeUpOutput = 6;
    constexpr uint8_t VolumeDownOutput = 7;
    constexpr std::string_view VolumeUp = "F811131311131113131113";
    constexpr std::string_view VolumeDown = "F811131311131113131131";
    constexpr std::string_view OtherRemote = "F833111113131113131113";
    constexpr std::string_view LongKey = "F811111111111111113131313131313131313111111131111131313";

    void LearnVolumeKeys(PushButtonIrModule& module)
    {
        TEST_ASSERT_TRUE(module.SetRemoteKey(VolumeUpOutput, IrCode::TryParse(VolumeUp)));
        TEST_ASSERT_TRUE(module.SetRemoteKey(VolumeDownOutput, IrCode::TryParse(VolumeDown)));
    }

    // The answers to a poll and to the reads of the whole code
    void QueueIrCode(MockBus& bus, std::string_view code)
    {
        bus.QueueResponse(Status(IrCodeReceived));
        for (size_t start = 0; start <= code.size() && start < IrCode::MaxLengths; start += 4)
        {
            uint16_t data = 0;
            for (size_t i = start; i < std::min(start + 4, code.size()); i++)
                data |= (code[i] == 'F' ? 15 : code[i] - '0') << ((i - start) * 4);
            bus.QueueResponse(Status(data));
        }
    }
}

void setUp(void)
{
}

void tearDown(void)
{
}

void PushButtonIrModule_CreatedByFactory_AlwaysHasSixButtons()
{
    MockBus bus;

    for (const uint16_t initialData : { 0x0000, 0x1000 })
    {
        // Act
        const auto module = ModuleFactory::CreateModule(bus, ModuleType::PushButtonWithIr, Address, initialData);

        // Assert
        TEST_ASSERT_NOT_NULL(module.get());
        TEST_ASSERT_TRUE(module->GetType() == ModuleType::PushButtonWithIr);
        TEST_ASSERT_EQUAL(NumberOfButtons, module->GetPinCount(PinDirection::Output));
        TEST_ASSERT_EQUAL(0, module->GetPinCount(PinDirection::Input));
        TEST_ASSERT_EQUAL_HEX16(0, module->GenerateInitialData());
        AssertNothingPressed(*module);
    }
}

void PushButtonIrModule_Process_NothingPressed_PollsWithTheStatusCommand()
{
    // Arrange
    MockBus bus;
    PushButtonIrModule module(bus, Address);
    bus.QueueResponse(NothingChanged);

    // Act
    const auto response = module.Process();

    // Assert
    TEST_ASSERT_TRUE(response.Success);
    TEST_ASSERT_FALSE(response.BoostPriority);
    TEST_ASSERT_EQUAL(Address, bus.LastExchangeAddress);
    TEST_ASSERT_FALSE(bus.LastForceDataExchange);
    TEST_ASSERT_EQUAL(1, bus.SentData.size());
    TEST_ASSERT_EQUAL_HEX16(RequestStatus, bus.SentData[0]);
    AssertNothingPressed(module);
}

void PushButtonIrModule_Process_ButtonPressed_SetsOnlyItsPin()
{
    constexpr uint16_t masks[NumberOfButtons] = { 0x10, 0x20, 0x08, 0x04, 0x02, 0x01 };

    for (size_t pressed = 0; pressed < NumberOfButtons; pressed++)
    {
        // Arrange
        MockBus bus;
        PushButtonIrModule module(bus, Address);
        const uint16_t repeated = (masks[pressed] & 0x0F) << 8;
        bus.QueueResponse(Status(masks[pressed] | repeated));

        // Act
        const auto response = module.Process();

        // Assert
        TEST_ASSERT_TRUE(response.Success);
        TEST_ASSERT_TRUE(response.BoostPriority);
        for (size_t i = 0; i < NumberOfButtons; i++)
            TEST_ASSERT_EQUAL(i == pressed, IsPressed(module, i));
    }
}

void PushButtonIrModule_Process_ButtonHeldThenReleased()
{
    // Arrange
    MockBus bus;
    PushButtonIrModule module(bus, Address);
    bus.QueueResponse(Status(0x0010));
    bus.QueueResponse(Status(0x0010));
    bus.QueueResponse(Status(0x0000));
    module.Process();

    // Act & Assert: held
    TEST_ASSERT_TRUE(module.Process().BoostPriority);
    TEST_ASSERT_TRUE(bus.LastForceDataExchange);
    TEST_ASSERT_TRUE(IsPressed(module, 0));

    // Act & Assert: released
    TEST_ASSERT_FALSE(module.Process().BoostPriority);
    AssertNothingPressed(module);
}

void PushButtonIrModule_Process_FailedPoll_KeepsTheButtons()
{
    // Arrange
    MockBus bus;
    PushButtonIrModule module(bus, Address);
    bus.QueueResponse(Status(0x0010));
    bus.QueueResponse(NoAnswer);
    module.Process();

    // Act
    const auto response = module.Process();

    // Assert
    TEST_ASSERT_FALSE(response.Success);
    TEST_ASSERT_TRUE(IsPressed(module, 0));
}

void PushButtonIrModule_Process_IrCodeReceived_ClearsItWithoutPressingAButton()
{
    // Arrange
    MockBus bus;
    PushButtonIrModule module(bus, Address);
    bus.QueueResponse(Status(IrCodeReceived));
    bus.QueueResponse(Status(0));

    // Act
    const auto response = module.Process();

    // Assert
    TEST_ASSERT_TRUE(response.Success);
    TEST_ASSERT_FALSE(response.BoostPriority);
    TEST_ASSERT_EQUAL(2, bus.SentData.size());
    TEST_ASSERT_EQUAL_HEX16(ClearIrCode, bus.SentData[1]);
    TEST_ASSERT_TRUE(bus.LastForceDataExchange);
    AssertNothingPressed(module);
}

void PushButtonIrModule_Process_ClearingTheIrCodeFails_StillReportsTheButtonAndTriesAgain()
{
    // Arrange
    MockBus bus;
    PushButtonIrModule module(bus, Address);
    bus.QueueResponse(Status(IrCodeReceived | 0x0020));
    bus.QueueResponse(NoAnswer);
    bus.QueueResponse(Status(IrCodeReceived));
    bus.QueueResponse(Status(0));

    // Act & Assert
    TEST_ASSERT_TRUE(module.Process().Success);
    TEST_ASSERT_TRUE(IsPressed(module, 1));

    TEST_ASSERT_TRUE(module.Process().Success);
    TEST_ASSERT_EQUAL(4, bus.SentData.size());
    TEST_ASSERT_EQUAL_HEX16(ClearIrCode, bus.SentData[3]);
    AssertNothingPressed(module);
}

void PushButtonIrModule_Process_LearnedKey_PressedUntilReleased()
{
    // Arrange
    MockBus bus;
    PushButtonIrModule module(bus, Address);
    LearnVolumeKeys(module);
    QueueIrCode(bus, VolumeDown);

    // Act & Assert: pressed
    TEST_ASSERT_TRUE(module.Process().BoostPriority);
    TEST_ASSERT_EQUAL(8, bus.SentData.size());
    TEST_ASSERT_EQUAL_HEX16(0xFF01, bus.SentData[1]);
    TEST_ASSERT_EQUAL_HEX16(0xFF06, bus.SentData[6]);
    TEST_ASSERT_EQUAL_HEX16(AcceptIrCode, bus.SentData[7]);
    TEST_ASSERT_TRUE(IsPressed(module, VolumeDownOutput));
    TEST_ASSERT_FALSE(IsPressed(module, VolumeUpOutput));
    AssertNothingPressed(module);

    // Act & Assert: held, which does not read the code again
    bus.ClearCalls();
    bus.QueueResponse(Status(IrCodeReceived));
    bus.QueueResponse(Status(0));
    TEST_ASSERT_TRUE(module.Process().BoostPriority);
    TEST_ASSERT_EQUAL(2, bus.SentData.size());
    TEST_ASSERT_EQUAL_HEX16(AcceptIrCode, bus.SentData[1]);
    TEST_ASSERT_TRUE(IsPressed(module, VolumeDownOutput));

    // Act & Assert: released
    bus.QueueResponse(NothingChanged);
    TEST_ASSERT_FALSE(module.Process().BoostPriority);
    TEST_ASSERT_FALSE(IsPressed(module, VolumeDownOutput));
}

void PushButtonIrModule_Process_UnknownKey_StopsReadingAndClearsIt()
{
    // Arrange
    MockBus bus;
    PushButtonIrModule module(bus, Address);
    LearnVolumeKeys(module);
    bus.QueueResponse(Status(IrCodeReceived));
    bus.QueueResponse(Status(0x338F));

    // Act
    const auto response = module.Process();

    // Assert
    TEST_ASSERT_TRUE(response.Success);
    TEST_ASSERT_FALSE(response.BoostPriority);
    TEST_ASSERT_EQUAL(3, bus.SentData.size());
    TEST_ASSERT_EQUAL_HEX16(ClearIrCode, bus.SentData[2]);
    TEST_ASSERT_FALSE(IsPressed(module, VolumeUpOutput));
    TEST_ASSERT_FALSE(IsPressed(module, VolumeDownOutput));
}

void PushButtonIrModule_Process_ReadingTheCodeFails_ReadsItAgainAtTheNextPoll()
{
    // Arrange
    MockBus bus;
    PushButtonIrModule module(bus, Address);
    LearnVolumeKeys(module);
    bus.QueueResponse(Status(IrCodeReceived));
    bus.QueueResponse(Status(0x118F));
    bus.QueueResponse(NoAnswer);
    QueueIrCode(bus, VolumeUp);

    // Act & Assert
    TEST_ASSERT_TRUE(module.Process().Success);
    TEST_ASSERT_EQUAL(3, bus.SentData.size());
    TEST_ASSERT_FALSE(IsPressed(module, VolumeUpOutput));

    TEST_ASSERT_TRUE(module.Process().Success);
    TEST_ASSERT_TRUE(IsPressed(module, VolumeUpOutput));
}

void PushButtonIrModule_Process_ButtonDuringRemoteKey_BothArePressed()
{
    // Arrange
    MockBus bus;
    PushButtonIrModule module(bus, Address);
    LearnVolumeKeys(module);
    QueueIrCode(bus, VolumeUp);
    module.Process();
    bus.ClearCalls();
    bus.QueueResponse(Status(IrCodeReceived | 0x0010));

    // Act
    module.Process();

    // Assert
    TEST_ASSERT_TRUE(IsPressed(module, 0));
    TEST_ASSERT_TRUE(IsPressed(module, VolumeUpOutput));
}

void PushButtonIrModule_StoppedAnswering_ReleasesTheRemoteKey()
{
    // Arrange
    MockBus bus;
    PushButtonIrModule module(bus, Address);
    LearnVolumeKeys(module);
    QueueIrCode(bus, VolumeUp);
    module.Process();
    bus.SucceedsWhenQueueIsEmpty = false;
    while (bus.ResponseQueue.size() > 0)
        bus.ResponseQueue.pop();

    // Act
    for (uint32_t tick = 0; tick < 1024; tick++)
        module.Tick(tick);

    // Assert
    TEST_ASSERT_FALSE(module.IsAnswering());
    TEST_ASSERT_FALSE(IsPressed(module, VolumeUpOutput));
}

void PushButtonIrModule_Learning_CapturesTheCodeWithoutPressingAKey()
{
    // Arrange
    MockBus bus;
    PushButtonIrModule module(bus, Address);
    LearnVolumeKeys(module);
    module.StartLearning();
    QueueIrCode(bus, VolumeUp);

    // Act
    module.Process();

    // Assert
    TEST_ASSERT_EQUAL_HEX16(AcceptIrCode, bus.SentData.back());
    TEST_ASSERT_EQUAL_STRING(VolumeUp.data(), module.GetCapturedCode()->Format().c_str());
    TEST_ASSERT_FALSE(IsPressed(module, VolumeUpOutput));

    // Act & Assert: the next key works as usual
    module.StopLearning();
    TEST_ASSERT_FALSE(module.GetCapturedCode().has_value());
    bus.QueueResponse(NothingChanged);
    module.Process();
    QueueIrCode(bus, VolumeUp);
    module.Process();
    TEST_ASSERT_TRUE(IsPressed(module, VolumeUpOutput));
}

void PushButtonIrModule_Learning_UnknownRemote_ReadsTheWholeCode()
{
    // Arrange
    MockBus bus;
    PushButtonIrModule module(bus, Address);
    LearnVolumeKeys(module);
    module.StartLearning();
    QueueIrCode(bus, OtherRemote);

    // Act
    module.Process();

    // Assert
    TEST_ASSERT_EQUAL_STRING(OtherRemote.data(), module.GetCapturedCode()->Format().c_str());
}

void PushButtonIrModule_Learning_LongCode_KeepsWhatFits()
{
    // Arrange
    MockBus bus;
    PushButtonIrModule module(bus, Address);
    module.StartLearning();
    QueueIrCode(bus, LongKey);

    // Act
    module.Process();

    // Assert
    TEST_ASSERT_EQUAL(15, bus.SentData.size());
    TEST_ASSERT_EQUAL_HEX16(0xFF0D, bus.SentData[13]);
    TEST_ASSERT_EQUAL_STRING(std::string(LongKey.substr(0, IrCode::MaxLengths)).c_str(), module.GetCapturedCode()->Format().c_str());
}

void PushButtonIrModule_RemoteKeys_KeepTheirOutput()
{
    MockBus bus;
    PushButtonIrModule module(bus, Address);
    LearnVolumeKeys(module);
    TEST_ASSERT_EQUAL(8, module.GetPinCount(PinDirection::Output));

    // One in the middle leaves its output free for the next key
    module.SetRemoteKey(VolumeUpOutput, std::nullopt);
    module.RemoveUnusedOutputs();
    TEST_ASSERT_EQUAL(8, module.GetPinCount(PinDirection::Output));
    TEST_ASSERT_EQUAL(VolumeDownOutput, *module.FindRemoteKey(*IrCode::TryParse(VolumeDown)));
    TEST_ASSERT_EQUAL(VolumeUpOutput, *module.FindFreeOutput());

    // The last one takes the unused ones before it along
    module.SetRemoteKey(VolumeDownOutput, std::nullopt);
    module.RemoveUnusedOutputs();
    TEST_ASSERT_EQUAL(NumberOfButtons, module.GetPinCount(PinDirection::Output));
}

void PushButtonIrModule_SetRemoteKey_OutputOutOfRange_Fails()
{
    MockBus bus;
    PushButtonIrModule module(bus, Address);
    const auto code = IrCode::TryParse(VolumeUp);

    TEST_ASSERT_FALSE(module.SetRemoteKey(NumberOfButtons - 1, code));
    TEST_ASSERT_FALSE(module.SetRemoteKey(NumberOfButtons + PushButtonIrModule::MaxRemoteKeys, code));
    TEST_ASSERT_EQUAL(NumberOfButtons, module.GetPinCount(PinDirection::Output));

    TEST_ASSERT_TRUE(module.SetRemoteKey(NumberOfButtons + PushButtonIrModule::MaxRemoteKeys - 1, code));
}

void PushButtonIrModule_StoredData_RoundTrips()
{
    MockBus bus;
    PushButtonIrModule module(bus, Address);
    TEST_ASSERT_TRUE(module.TryLoadStoredData("RemoteKey.6", "")); // Forgotten
    TEST_ASSERT_TRUE(module.TryLoadStoredData("RemoteKey.7", "damaged"));
    TEST_ASSERT_TRUE(module.TryLoadStoredData("RemoteKey.8", "F8111"));
    TEST_ASSERT_EQUAL(9, module.GetPinCount(PinDirection::Output));

    IniWriter iniWriter;
    module.WriteStoredData(iniWriter);
    TEST_ASSERT_EQUAL_STRING("RemoteKey.6=\nRemoteKey.7=\nRemoteKey.8=F8111\n", iniWriter.GetContent().c_str());
}

void PushButtonIrModule_TryLoadStoredData_OtherKeys_AreIgnored()
{
    MockBus bus;
    PushButtonIrModule module(bus, Address);

    for (const char* key : { "Other", "RemoteKey.", "RemoteKey.x", "RemoteKey.6x", "RemoteKey.5", "RemoteKey.26", "RemoteKey.300" })
        TEST_ASSERT_FALSE(module.TryLoadStoredData(key, "F8111"));
    TEST_ASSERT_EQUAL(NumberOfButtons, module.GetPinCount(PinDirection::Output));
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(PushButtonIrModule_CreatedByFactory_AlwaysHasSixButtons);
    RUN_TEST(PushButtonIrModule_Process_NothingPressed_PollsWithTheStatusCommand);
    RUN_TEST(PushButtonIrModule_Process_ButtonPressed_SetsOnlyItsPin);
    RUN_TEST(PushButtonIrModule_Process_ButtonHeldThenReleased);
    RUN_TEST(PushButtonIrModule_Process_FailedPoll_KeepsTheButtons);
    RUN_TEST(PushButtonIrModule_Process_IrCodeReceived_ClearsItWithoutPressingAButton);
    RUN_TEST(PushButtonIrModule_Process_ClearingTheIrCodeFails_StillReportsTheButtonAndTriesAgain);
    RUN_TEST(PushButtonIrModule_Process_LearnedKey_PressedUntilReleased);
    RUN_TEST(PushButtonIrModule_Process_UnknownKey_StopsReadingAndClearsIt);
    RUN_TEST(PushButtonIrModule_Process_ReadingTheCodeFails_ReadsItAgainAtTheNextPoll);
    RUN_TEST(PushButtonIrModule_Process_ButtonDuringRemoteKey_BothArePressed);
    RUN_TEST(PushButtonIrModule_StoppedAnswering_ReleasesTheRemoteKey);
    RUN_TEST(PushButtonIrModule_Learning_CapturesTheCodeWithoutPressingAKey);
    RUN_TEST(PushButtonIrModule_Learning_UnknownRemote_ReadsTheWholeCode);
    RUN_TEST(PushButtonIrModule_Learning_LongCode_KeepsWhatFits);
    RUN_TEST(PushButtonIrModule_RemoteKeys_KeepTheirOutput);
    RUN_TEST(PushButtonIrModule_SetRemoteKey_OutputOutOfRange_Fails);
    RUN_TEST(PushButtonIrModule_StoredData_RoundTrips);
    RUN_TEST(PushButtonIrModule_TryLoadStoredData_OtherKeys_AreIgnored);

    return UNITY_END();
}
