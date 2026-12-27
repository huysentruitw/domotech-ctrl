#pragma once

#include <Bus.h>

#include "IIrCodeMatcher.h"
#include "Module.h"

#include <FunctionRef.h>

#include <memory>
#include <vector>

class ModuleScanner final
{
public:
    ModuleScanner(Bus& bus, const IIrCodeMatcher& irCodes) noexcept;
    std::vector<std::unique_ptr<Module>> DetectModules(FunctionRef<bool(uint8_t /*address*/)> skipAddress = [](uint8_t) { return false; }) const noexcept;

private:
    Bus& m_bus;
    const IIrCodeMatcher& m_irCodes;
};
