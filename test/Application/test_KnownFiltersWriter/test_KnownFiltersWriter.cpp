#include <unity.h>

#include <KnownFiltersWriter.h>

#include <string>
#include <vector>

void setUp(void)
{
}

void tearDown(void)
{
}

void KnownFiltersWriter_Write_SendsDescriptorOfEveryKnownFilter()
{
    // Arrange
    const std::string expectedIniContent =
        "[Filter]\n"
        "Type=Switch\n"
        "Input.0=Toggle,DigitalValue\n"
        "Input.1=Feedback,DigitalValue\n"
        "Input.2=On,DigitalValue\n"
        "Input.3=Off,DigitalValue\n"
        "Output.0=Control,DigitalValue\n"
        "Output.1=Feedback,DigitalValue\n"
        "\n"
        "[Filter]\n"
        "Type=Light\n"
        "Input.0=Toggle,DigitalValue\n"
        "Input.1=Feedback,DigitalValue\n"
        "Input.2=On,DigitalValue\n"
        "Input.3=Off,DigitalValue\n"
        "Output.0=Control,DigitalValue\n"
        "Output.1=Feedback,DigitalValue\n"
        "Setting.OnDuration=Seconds,0,0,86400,1\n"
        "Schedule=Enabled,Disabled\n"
        "\n"
        "[Filter]\n"
        "Type=Dimmer\n"
        "Input.0=Toggle,DigitalValue\n"
        "Input.1=On,DigitalValue\n"
        "Input.2=Off,DigitalValue\n"
        "Output.0=Control,DimmerControlValue\n"
        "Output.1=Feedback,DigitalValue\n"
        "Setting.OnDuration=Seconds,0,0,86400,1\n"
        "Setting.OnLevel=Percent,0,0,100,1\n"
        "Schedule=Enabled,Disabled\n"
        "\n"
        "[Filter]\n"
        "Type=Shutter\n"
        "Input.0=Open,DigitalValue\n"
        "Input.1=Close,DigitalValue\n"
        "Input.2=Stop,DigitalValue\n"
        "Input.3=OpenFeedback,DigitalValue\n"
        "Input.4=CloseFeedback,DigitalValue\n"
        "Output.0=Open,DigitalValue\n"
        "Output.1=Close,DigitalValue\n"
        "Setting.OpenTime=Seconds,0,0,600,0.5\n"
        "Setting.CloseTime=Seconds,0,0,600,0.5\n"
        "\n"
        "[Filter]\n"
        "Type=Climate\n"
        "Input.0=Temperature,TemperatureValue\n"
        "Input.1=Day,DigitalValue\n"
        "Input.2=Night,DigitalValue\n"
        "Input.3=Off,DigitalValue\n"
        "Input.4=Auto,DigitalValue\n"
        "Output.0=Valve,DigitalValue\n"
        "Setting.DayTemperature=Celsius,21,5,30,0.5\n"
        "Setting.NightTemperature=Celsius,17,5,30,0.5\n"
        "Schedule=Day,Night\n"
        "\n"
        "[Filter]\n"
        "Type=DigitalPassthrough\n"
        "Input.0=Input,DigitalValue\n"
        "Output.0=Output,DigitalValue\n"
        "\n"
        "[Filter]\n"
        "Type=HeatingSource\n"
        "Input.0=Demand1,DigitalValue\n"
        "Input.1=Demand2,DigitalValue\n"
        "Input.2=Demand3,DigitalValue\n"
        "Input.3=Demand4,DigitalValue\n"
        "Input.4=Demand5,DigitalValue\n"
        "Input.5=Demand6,DigitalValue\n"
        "Output.0=Boiler,DigitalValue\n"
        "Output.1=Pump,DigitalValue\n"
        "Setting.StartDelay=Seconds,120,0,1800,1\n"
        "Setting.PumpOverrun=Seconds,300,0,3600,1\n"
        "\n"
        "[Filter]\n"
        "Type=TemperatureSensor\n"
        "Input.0=Temperature,TemperatureValue\n"
        "\n"
        "[Filter]\n"
        "Type=Group\n"
        "Input.0=Off,DigitalValue\n"
        "Output.0=Any on,DigitalValue\n"
        "Members=Switch,Light,Dimmer\n";
    std::string sent;

    // Act
    const bool completed = KnownFiltersWriter::Write([&](std::string_view chunk)
    {
        sent.append(chunk);
        return true;
    });

    // Assert
    TEST_ASSERT_TRUE(completed);
    TEST_ASSERT_EQUAL_STRING(expectedIniContent.c_str(), sent.c_str());
}

void KnownFiltersWriter_Write_SendsEachFilterAsItsOwnChunk()
{
    // Arrange
    std::vector<std::string> chunks;

    // Act
    KnownFiltersWriter::Write([&](std::string_view chunk)
    {
        chunks.emplace_back(chunk);
        return true;
    });

    // Assert
    TEST_ASSERT_EQUAL(17, chunks.size());
    for (size_t i = 0; i < chunks.size(); i++)
    {
        if (i % 2 == 0)
            TEST_ASSERT_TRUE(chunks[i].starts_with("[Filter]\n"));
        else
            TEST_ASSERT_EQUAL_STRING("\n", chunks[i].c_str());
    }
}

void KnownFiltersWriter_Write_SendFails_StopsAndReturnsFalse()
{
    // Arrange
    int calls = 0;

    // Act
    const bool completed = KnownFiltersWriter::Write([&](std::string_view)
    {
        calls++;
        return false;
    });

    // Assert
    TEST_ASSERT_FALSE(completed);
    TEST_ASSERT_EQUAL(1, calls);
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(KnownFiltersWriter_Write_SendsDescriptorOfEveryKnownFilter);
    RUN_TEST(KnownFiltersWriter_Write_SendsEachFilterAsItsOwnChunk);
    RUN_TEST(KnownFiltersWriter_Write_SendFails_StopsAndReturnsFalse);

    return UNITY_END();
}
