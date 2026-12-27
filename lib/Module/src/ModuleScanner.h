#pragma once

#include <Bus.h>

#include "Module.h"
#include "ModuleFactoryFn.h"

#include <FunctionRef.h>

#include <memory>
#include <vector>

class ModuleScanner final
{
public:
    ModuleScanner(Bus& bus) noexcept;
    std::vector<std::unique_ptr<Module>> DetectModules(ModuleFactoryFn factory, FunctionRef<bool(uint8_t /*address*/)> skipAddress = [](uint8_t) { return false; }) const noexcept;

private:
    Bus& m_bus;
};
