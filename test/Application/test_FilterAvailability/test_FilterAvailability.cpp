#include <unity.h>

#include <Filters/DigitalPassthroughFilter.h>
#include <FilterAvailability.h>
#include <Filters/LightFilter.h>
#include <Modules/PushButtonModule.h>
#include <Modules/RelaisModule.h>
#include <Filters/ShutterFilter.h>

#include "../../Mocks/MockBus.h"
#include "../../Mocks/MockStorage.h"

#include <memory>
#include <utility>
#include <vector>

namespace
{
    constexpr uint8_t ButtonsAddress = 3;
    constexpr uint8_t RelaysAddress = 5;
    constexpr uint8_t OtherRelaysAddress = 7;

    struct House
    {
        MockBus Bus; // Never answers
        MockStorage Storage;
        ModuleCollection Modules { Storage, "Modules.ini" };
        FilterCollection Filters { Storage, "Filter.ini" };

        House()
        {
            std::vector<std::unique_ptr<Module>> modules;
            modules.push_back(std::make_unique<PushButtonModule>(Bus, ButtonsAddress, 8));
            modules.push_back(std::make_unique<RelaisModule>(Bus, RelaysAddress, 8));
            modules.push_back(std::make_unique<RelaisModule>(Bus, OtherRelaysAddress, 8));
            Modules.Add(std::move(modules));
        }

        std::weak_ptr<Pin> Button(size_t index) const { return Modules.TryGetModuleByAddress(ButtonsAddress)->GetPin(PinDirection::Output, index); }
        std::weak_ptr<Pin> Relay(uint8_t address, size_t index) const { return Modules.TryGetModuleByAddress(address)->GetPin(PinDirection::Input, index); }

        void Silence(uint8_t address)
        {
            for (uint16_t tick = 0; tick < 1024; tick++)
                Modules.TryGetModuleByAddress(address)->Tick(tick);
        }

        bool IsAvailable(const char* filterId) const { return DetermineFilterAvailability(Filters, Modules).at(filterId); }
    };
}

void setUp(void)
{
}

void tearDown(void)
{
}

void Light_NeedsItsRelayButNotItsButton()
{
    // Arrange
    House house;
    const auto light = house.Filters.AddFilter(std::make_unique<LightFilter>("light"), "");
    Pin::Connect(light->GetPin(PinDirection::Input, 0), house.Button(0));
    Pin::Connect(house.Relay(RelaysAddress, 0), light->GetPin(PinDirection::Output, 0));
    TEST_ASSERT_TRUE(house.IsAvailable("light"));

    // Act & Assert
    house.Silence(ButtonsAddress);
    TEST_ASSERT_TRUE(house.IsAvailable("light"));

    house.Silence(RelaysAddress);
    TEST_ASSERT_FALSE(house.IsAvailable("light"));
}

void Shutter_NeedsBothDirections()
{
    // Arrange
    House house;
    const auto shutter = house.Filters.AddFilter(std::make_unique<ShutterFilter>("shutter"), "");
    Pin::Connect(house.Relay(RelaysAddress, 0), shutter->GetPin(PinDirection::Output, 0));
    Pin::Connect(house.Relay(OtherRelaysAddress, 0), shutter->GetPin(PinDirection::Output, 1));
    TEST_ASSERT_TRUE(house.IsAvailable("shutter"));

    // Act
    house.Silence(OtherRelaysAddress);

    // Assert
    TEST_ASSERT_FALSE(house.IsAvailable("shutter"));
}

void DigitalPassthrough_NeedsTheModuleItReads()
{
    // Arrange
    House house;
    const auto sensor = house.Filters.AddFilter(std::make_unique<DigitalPassthroughFilter>("sensor"), "");
    Pin::Connect(sensor->GetPin(PinDirection::Input, 0), house.Button(0));
    Pin::Connect(house.Relay(RelaysAddress, 0), sensor->GetPin(PinDirection::Output, 0));

    // Act & Assert
    house.Silence(RelaysAddress);
    TEST_ASSERT_TRUE(house.IsAvailable("sensor"));

    house.Silence(ButtonsAddress);
    TEST_ASSERT_FALSE(house.IsAvailable("sensor"));
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(Light_NeedsItsRelayButNotItsButton);
    RUN_TEST(Shutter_NeedsBothDirections);
    RUN_TEST(DigitalPassthrough_NeedsTheModuleItReads);

    return UNITY_END();
}
