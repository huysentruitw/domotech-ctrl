#pragma once

#include "FunctionRef.h"

class IGraphAccess
{
public:
    virtual ~IGraphAccess() noexcept = default;

    virtual void RunWithGraphLocked(FunctionRef<void()> action) noexcept = 0;
};
