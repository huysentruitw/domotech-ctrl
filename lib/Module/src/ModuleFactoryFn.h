#pragma once

#include "Module.h"

#include <FunctionRef.h>

#include <cstdint>
#include <memory>

// Creates a module, or returns null when its type is not supported
using ModuleFactoryFn = FunctionRef<std::unique_ptr<Module>(ModuleType /*type*/, uint8_t /*address*/, uint16_t /*initialData*/)>;
