#include <unity.h>

#include <vector>

#include <Bus.h>
#include "../../Mocks/MockBusDriver.h"
#include "../../Mocks/MockDiagnosticEventListener.h"

void setUp(void)
{
    // set stuff up here
}

void tearDown(void)
{
    // clean stuff up here
}

void Exchange_FlushesInput()
{
    // Arrange
    MockBusDriver driver;
    MockDiagnosticEventListener listener;
    Bus bus(driver, listener);

    // Act
    auto response = bus.Exchange(0x01, 0x1234, true);

    // Assert
    TEST_ASSERT_TRUE(driver.FlushInputCalled);
}

void Exchange_NoDataExchange_Successful()
{
    // Arrange
    MockBusDriver driver;
    MockDiagnosticEventListener listener;
    Bus bus(driver, listener);
    uint8_t expectedBytesWritten[] = { 0xC4, 0xF1 };
    driver.BytesToRead = { 0xD5 }; // Simulate a success response from the bus

    // Act
    auto response = bus.Exchange(0x14, 0x1234, /*forceDataExchange*/ false, /*retries:*/ 0);

    // Assert
    TEST_ASSERT_EQUAL(2, driver.BytesWritten.size());
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedBytesWritten, driver.BytesWritten.data(), 2);
    TEST_ASSERT_TRUE(response.Success);
    TEST_ASSERT_FALSE(response.RespondedWithTypeAndData); // Poll does not respond with type and data
}

void Exchange_ForceDataExchange_Successful()
{
    // Arrange
    MockBusDriver driver;
    MockDiagnosticEventListener listener;
    Bus bus(driver, listener);
    uint8_t expectedBytesWritten[] = { 0xC4, 0xE1, 0x94, 0x93, 0x92, 0x91, 0xBC };
    driver.BytesToRead = { 0x84, 0xB5, 0xA8, 0xA7, 0xA6, 0xA5, 0xBC };

    // Act
    auto response = bus.Exchange(0x14, 0x1234, /*forceDataExchange*/ true, /*retries:*/ 0);

    // Assert
    TEST_ASSERT_EQUAL(7, driver.BytesWritten.size());
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedBytesWritten, driver.BytesWritten.data(), 7);
    TEST_ASSERT_TRUE(response.Success);
    TEST_ASSERT_TRUE(response.RespondedWithTypeAndData); // Exchange responds with type and data
    TEST_ASSERT_EQUAL_UINT8(0x04, response.ModuleType); // Module type is 0x04
    TEST_ASSERT_EQUAL_UINT16(0x5678, response.Data); // Response data is 0x5678
}

void Exchange_Answer_IsReportedWithItsRetries()
{
    // Arrange
    MockBusDriver driver;
    MockDiagnosticEventListener listener;
    Bus bus(driver, listener);
    driver.BytesToRead = { 0xD4, 0xD4, 0xD5, 0xD5 }; // Twice the wrong parity, then two good answers

    // Act
    bus.Exchange(0x14, 0x1234, false);
    bus.Exchange(0x14, 0x1234, false);

    // Assert
    const std::vector<std::pair<uint8_t, uint8_t>> expected = { { 0x14, 2 }, { 0x14, 0 } };
    TEST_ASSERT_TRUE(listener.Answered == expected);
    TEST_ASSERT_TRUE(listener.NotAnswered.empty());
}

void Exchange_NoAnswer_IsReportedOnce()
{
    // Arrange
    MockBusDriver driver;
    MockDiagnosticEventListener listener;
    Bus bus(driver, listener);

    // Act
    bus.Exchange(0x14, 0x1234, false);

    // Assert
    const std::vector<uint8_t> expected = { 0x14 };
    TEST_ASSERT_TRUE(listener.NotAnswered == expected);
    TEST_ASSERT_TRUE(listener.Answered.empty());
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(Exchange_FlushesInput);
    RUN_TEST(Exchange_NoDataExchange_Successful);
    RUN_TEST(Exchange_ForceDataExchange_Successful);
    RUN_TEST(Exchange_Answer_IsReportedWithItsRetries);
    RUN_TEST(Exchange_NoAnswer_IsReportedOnce);

    return UNITY_END();
}