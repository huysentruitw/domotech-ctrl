#pragma once

#include <IHealthSource.h>

class MockHealthSource final : public IHealthSource
{
public:
    ControllerHealth Health;

    ControllerHealth GetHealth() noexcept override { return Health; }
};
