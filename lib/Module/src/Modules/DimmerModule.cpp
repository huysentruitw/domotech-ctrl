#include "DimmerModule.h"

#include <PinFactory.h>

DimmerModule::DimmerModule(const Bus& bus, const uint8_t address, const uint8_t numberOfChannels) noexcept
    : Module(bus, address, ModuleType::Dimmer)
    , m_numberOfChannels(numberOfChannels)
{
    m_inputPins.reserve(m_numberOfChannels);
    for (uint8_t i = 0; i < m_numberOfChannels; ++i)
        m_inputPins.emplace_back(PinFactory::CreateInputPin<DimmerControlValue>(this));
}

std::unique_ptr<DimmerModule> DimmerModule::CreateFromInitialData(const Bus& bus, const uint8_t address, const uint16_t initialData) noexcept
{
    return std::make_unique<DimmerModule>(bus, address, 16);
}

uint16_t DimmerModule::GenerateInitialData() const noexcept
{
    return 0;
}

ProcessResponse DimmerModule::Process() noexcept
{
    auto response = Exchange(0x00, false);
    return { .Success = response.Success };
}

void DimmerModule::OnPinStateChanged(const Pin& pin) noexcept
{
    UpdateOutput(pin);
}

bool DimmerModule::SendOutput(uint8_t index, const Pin& pin) const noexcept
{
    const auto value = pin.GetStateAs<DimmerControlValue>();

    // CMD2 - Set dimmer time, CMD1 - Set dimmer percentage
    return Exchange(0x02 | (value.GetFadeTimeInSeconds() << 8), true).Success
        && Exchange(0x01 | (value.GetPercentage() << 8) | ((index + 1) << 4), true).Success;
}
