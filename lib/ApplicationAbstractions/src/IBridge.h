#pragma once

#include <Filter.h>

#include <memory>

class IBridge
{
public:
    virtual ~IBridge() noexcept = default;

    virtual bool RegisterAsDevice(std::weak_ptr<Filter> filter) noexcept = 0;
    virtual bool UnregisterAsDevice(std::weak_ptr<Filter> filter) noexcept = 0;

    // A module stopped answering, answers again, or was forgotten. Called with the graph locked
    virtual void OnModuleHealthChanged() noexcept = 0;
};
