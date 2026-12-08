#pragma once

#include "CreateFilterResult.h"
#include "DetectModulesResult.h"
#include "RemoveFilterStatus.h"
#include "FilterCollection.h"
#include "ModuleCollection.h"
#include "ScanLed.h"

#include <Filter.h>
#include <IBridge.h>
#include <IGraphAccess.h>
#include <IStorage.h>
#include <Lock.h>

#include <cstdint>
#include <memory>
#include <string_view>

class Manager final : public IGraphAccess
{
public:
    Manager(IStorage& storage, IBridge& bridge) noexcept;

    void Start() noexcept;
    void ProcessNext() noexcept;
    void Every100Ms() noexcept;

    DetectModulesResult DetectModules() noexcept;
    bool ForgetModule(uint8_t address) noexcept;
    void ForgetEverything() noexcept;

    CreateFilterResult CreateFilter(std::string_view id, std::string_view typeName, std::string_view connections) noexcept;
    RemoveFilterStatus RemoveFilter(std::string_view id) noexcept;

    void RunWithGraphLocked(FunctionRef<void()> action) noexcept override;

private:
    Lock m_syncRoot;
    IStorage& m_storage;
    IBridge& m_bridge;
    BusDriver m_busDriver;
    Bus m_bus;
    ModuleCollection m_modules;
    FilterCollection m_filters;

    uint16_t m_tick = 0;
    ScanLed m_scanLed;

    std::unique_ptr<Filter> CreateAndConnectFilter(std::string_view id, std::string_view typeName, std::string_view connections, CreateFilterResult& result) const noexcept;
};
