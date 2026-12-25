#include <unity.h>

#include <Filters/TemperatureSensorFilter.h>
#include <PinFactory.h>

#include <memory>
#include <string>
#include <variant>

void setUp(void)
{
}

void tearDown(void)
{
}

void TemperatureSensorFilter_Constructor_CreatesATemperatureInput()
{
    // Arrange
    TemperatureSensorFilter filter;

    // Act
    const auto inputPin = filter.GetPin(PinDirection::Input, 0).lock();

    // Assert
    TEST_ASSERT_EQUAL(FilterType::TemperatureSensor, filter.GetType());
    TEST_ASSERT_EQUAL(1, filter.GetPinCount(PinDirection::Input));
    TEST_ASSERT_EQUAL(0, filter.GetPinCount(PinDirection::Output));
    TEST_ASSERT_NOT_NULL(inputPin.get());
    TEST_ASSERT_EQUAL_STRING("Temperature", std::string(inputPin->GetName()).c_str());
    TEST_ASSERT_TRUE(std::holds_alternative<TemperatureValue>(inputPin->GetState()));
}

void TemperatureSensorFilter_NotConnected_HasNoTemperature()
{
    // Arrange
    TemperatureSensorFilter filter;

    // Act
    const auto temperature = filter.GetTemperature();

    // Assert
    TEST_ASSERT_FALSE(temperature.has_value());
}

void TemperatureSensorFilter_Connected_ReportsTheMeasuredTemperature()
{
    // Arrange
    TemperatureSensorFilter filter;
    auto sensor = PinFactory::CreateOutputPin<TemperatureValue>(TemperatureValue(19.5f));

    // Act
    Pin::Connect(filter.GetPin(PinDirection::Input, 0), sensor);
    sensor->SetState(TemperatureValue(20.5f));

    // Assert
    TEST_ASSERT_TRUE(filter.GetTemperature().has_value());
    TEST_ASSERT_EQUAL_FLOAT(20.5f, *filter.GetTemperature());
}

void TemperatureSensorFilter_ConnectedBeforeFirstReading_HasNoTemperature()
{
    // Arrange
    TemperatureSensorFilter filter;
    auto sensor = PinFactory::CreateOutputPin<TemperatureValue>();

    // Act
    Pin::Connect(filter.GetPin(PinDirection::Input, 0), sensor);

    // Assert
    TEST_ASSERT_FALSE(filter.GetTemperature().has_value());
}

void TemperatureSensorFilter_FirstReadingAfterConnecting_ReportsTheTemperature()
{
    // Arrange
    TemperatureSensorFilter filter;
    auto sensor = PinFactory::CreateOutputPin<TemperatureValue>();
    Pin::Connect(filter.GetPin(PinDirection::Input, 0), sensor);

    // Act
    sensor->SetState(TemperatureValue(21.5f));

    // Assert
    TEST_ASSERT_TRUE(filter.GetTemperature().has_value());
    TEST_ASSERT_EQUAL_FLOAT(21.5f, *filter.GetTemperature());
}

void TemperatureSensorFilter_Disconnected_HasNoTemperature()
{
    // Arrange
    TemperatureSensorFilter filter;
    auto sensor = PinFactory::CreateOutputPin<TemperatureValue>(TemperatureValue(19.5f));
    Pin::Connect(filter.GetPin(PinDirection::Input, 0), sensor);

    // Act
    Pin::Disconnect(filter.GetPin(PinDirection::Input, 0), sensor);

    // Assert
    TEST_ASSERT_FALSE(filter.GetTemperature().has_value());
}

void TemperatureSensorFilter_TemperatureBecomesUnknown_HasNoTemperature()
{
    // Arrange
    TemperatureSensorFilter filter;
    auto sensor = PinFactory::CreateOutputPin<TemperatureValue>(TemperatureValue(19.5f));
    Pin::Connect(filter.GetPin(PinDirection::Input, 0), sensor);

    // Act
    sensor->SetState(TemperatureValue());

    // Assert
    TEST_ASSERT_FALSE(filter.GetTemperature().has_value());
}

void TemperatureSensorFilter_TemperatureChange_TogglesTheStateChangedPin()
{
    // Arrange
    TemperatureSensorFilter filter;
    auto sensor = PinFactory::CreateOutputPin<TemperatureValue>(TemperatureValue(19.5f));
    Pin::Connect(filter.GetPin(PinDirection::Input, 0), sensor);
    auto stateChanged = filter.GetStateChangedPin().lock();
    const bool before = stateChanged->GetStateAs<DigitalValue>();

    // Act
    sensor->SetState(TemperatureValue(20.0f));

    // Assert
    TEST_ASSERT_NOT_EQUAL(before, static_cast<bool>(stateChanged->GetStateAs<DigitalValue>()));
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(TemperatureSensorFilter_Constructor_CreatesATemperatureInput);
    RUN_TEST(TemperatureSensorFilter_NotConnected_HasNoTemperature);
    RUN_TEST(TemperatureSensorFilter_Connected_ReportsTheMeasuredTemperature);
    RUN_TEST(TemperatureSensorFilter_ConnectedBeforeFirstReading_HasNoTemperature);
    RUN_TEST(TemperatureSensorFilter_FirstReadingAfterConnecting_ReportsTheTemperature);
    RUN_TEST(TemperatureSensorFilter_Disconnected_HasNoTemperature);
    RUN_TEST(TemperatureSensorFilter_TemperatureBecomesUnknown_HasNoTemperature);
    RUN_TEST(TemperatureSensorFilter_TemperatureChange_TogglesTheStateChangedPin);

    return UNITY_END();
}
