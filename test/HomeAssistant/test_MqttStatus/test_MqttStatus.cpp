#include <unity.h>
#include <MqttStatus.h>

#include <cstring>
#include <string>

void setUp(void) {}
void tearDown(void) {}

namespace
{
    std::string Describe(const MqttStatus& status, uint32_t now)
    {
        char text[128];
        const size_t length = status.Describe(now, text, sizeof(text));
        TEST_ASSERT_EQUAL(strlen(text), length);
        return text;
    }

    std::string Duration(uint32_t seconds)
    {
        char text[16];
        MqttStatus::FormatDuration(seconds, text, sizeof(text));
        return text;
    }
}

void Describe_BeforeStart_IsNotStarted()
{
    MqttStatus status;
    TEST_ASSERT_EQUAL(MqttState::NotStarted, status.GetState());
    TEST_ASSERT_EQUAL_STRING("not started", Describe(status, 100).c_str());
}

void Describe_Started_IsConnectingSinceStart()
{
    MqttStatus status;
    status.OnStarted(10);
    TEST_ASSERT_EQUAL_STRING("connecting for 5s", Describe(status, 15).c_str());
}

void Describe_FailedAttempts_KeepCountingFromStartAndShowLastError()
{
    MqttStatus status;
    status.OnStarted(10);
    status.OnError(MqttError::HostNotFound);
    status.OnDisconnected(12); // esp-mqtt reports each failed attempt as a disconnect
    status.OnConnectionRefused(4);
    status.OnDisconnected(22);

    TEST_ASSERT_EQUAL(MqttState::Connecting, status.GetState());
    TEST_ASSERT_EQUAL_STRING("connecting for 1m 20s (bad username or password)", Describe(status, 90).c_str());
}

void Describe_Connected_ClearsErrorAndCountsFromConnect()
{
    MqttStatus status;
    status.OnStarted(10);
    status.OnError(MqttError::Timeout);
    status.OnConnected(20);

    TEST_ASSERT_EQUAL(MqttError::None, status.GetLastError());
    TEST_ASSERT_EQUAL_STRING("connected for 2h 0m", Describe(status, 20 + 7200).c_str());
}

void Describe_LostConnection_IsDisconnectedSinceLoss()
{
    MqttStatus status;
    status.OnStarted(0);
    status.OnConnected(5);
    status.OnDisconnected(100);
    status.OnError(MqttError::ConnectionFailed);
    status.OnDisconnected(110); // Failed retry

    TEST_ASSERT_EQUAL(MqttState::Disconnected, status.GetState());
    TEST_ASSERT_EQUAL_STRING("disconnected for 30s (broker unreachable or refusing connections)", Describe(status, 130).c_str());
}

void Describe_Reconnected_IsConnectedAgain()
{
    MqttStatus status;
    status.OnStarted(0);
    status.OnConnected(5);
    status.OnDisconnected(100);
    status.OnConnected(150);

    TEST_ASSERT_EQUAL_STRING("connected for 10s", Describe(status, 160).c_str());
}

void Describe_ClockBeforeStateChange_ShowsZero()
{
    MqttStatus status;
    status.OnStarted(50);
    TEST_ASSERT_EQUAL_STRING("connecting for 0s", Describe(status, 40).c_str());
}

void Describe_SmallBuffer_IsTruncated()
{
    MqttStatus status;
    status.OnStarted(0);
    status.OnConnectionRefused(5);

    char text[12];
    TEST_ASSERT_EQUAL(11, status.Describe(30, text, sizeof(text)));
    TEST_ASSERT_EQUAL_STRING("connecting ", text);

    TEST_ASSERT_EQUAL(0, status.Describe(30, text, 0));
}

void OnConnectionRefused_MapsReturnCodes()
{
    const MqttError expected[] =
    {
        MqttError::Refused,
        MqttError::RefusedProtocol,
        MqttError::RefusedClientId,
        MqttError::RefusedServerUnavailable,
        MqttError::RefusedBadCredentials,
        MqttError::RefusedNotAuthorized,
        MqttError::Refused,
    };

    for (uint8_t code = 0; code < sizeof(expected) / sizeof(expected[0]); ++code)
    {
        MqttStatus status;
        status.OnConnectionRefused(code);
        TEST_ASSERT_EQUAL(expected[code], status.GetLastError());
    }
}

void FormatDuration_PicksTwoLargestUnits()
{
    TEST_ASSERT_EQUAL_STRING("0s", Duration(0).c_str());
    TEST_ASSERT_EQUAL_STRING("59s", Duration(59).c_str());
    TEST_ASSERT_EQUAL_STRING("1m 0s", Duration(60).c_str());
    TEST_ASSERT_EQUAL_STRING("59m 59s", Duration(3599).c_str());
    TEST_ASSERT_EQUAL_STRING("1h 0m", Duration(3600).c_str());
    TEST_ASSERT_EQUAL_STRING("23h 59m", Duration(86399).c_str());
    TEST_ASSERT_EQUAL_STRING("1d 0h", Duration(86400).c_str());
    TEST_ASSERT_EQUAL_STRING("49710d 6h", Duration(UINT32_MAX).c_str());
}

int main(int argc, char** argv)
{
    UNITY_BEGIN();

    RUN_TEST(Describe_BeforeStart_IsNotStarted);
    RUN_TEST(Describe_Started_IsConnectingSinceStart);
    RUN_TEST(Describe_FailedAttempts_KeepCountingFromStartAndShowLastError);
    RUN_TEST(Describe_Connected_ClearsErrorAndCountsFromConnect);
    RUN_TEST(Describe_LostConnection_IsDisconnectedSinceLoss);
    RUN_TEST(Describe_Reconnected_IsConnectedAgain);
    RUN_TEST(Describe_ClockBeforeStateChange_ShowsZero);
    RUN_TEST(Describe_SmallBuffer_IsTruncated);
    RUN_TEST(OnConnectionRefused_MapsReturnCodes);
    RUN_TEST(FormatDuration_PicksTwoLargestUnits);

    return UNITY_END();
}
