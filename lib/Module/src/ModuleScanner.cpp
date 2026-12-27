#include "ModuleScanner.h"
#include "ModuleFactory.h"

#include <memory>

#ifndef NATIVE_BUILD
    #include "freertos/FreeRTOS.h"
#endif

ModuleScanner::ModuleScanner(Bus& bus, const IIrCodeMatcher& irCodes) noexcept
    : m_bus(bus)
    , m_irCodes(irCodes)
{
}

std::vector<std::unique_ptr<Module>> ModuleScanner::DetectModules(FunctionRef<bool(uint8_t /*address*/)> skipAddress) const noexcept
{
    std::vector<std::unique_ptr<Module>> foundModules;
    
    for (uint8_t address = 1; address < 128; address++)
    {
        if (skipAddress(address))
            continue;

        auto response = m_bus.Exchange(address, 0, true);

        if (!response.Success || !response.RespondedWithTypeAndData)
            continue;

        auto module = ModuleFactory::CreateModule(m_bus, m_irCodes, static_cast<ModuleType>(response.ModuleType), address, response.Data);

        if (module == nullptr)
            continue; // Module type not recognized, skip this address

        foundModules.push_back(std::move(module));

#ifndef NATIVE_BUILD        
        vTaskDelay(1);  // Let other tasks run, then resume
#endif
    }

    return foundModules;
}
