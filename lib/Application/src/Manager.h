#pragma once

#include "CreateFilterResult.h"
#include "DetectModulesResult.h"
#include "RemoveFilterStatus.h"
#include "UpdateFilterResult.h"
#include "FilterCollection.h"
#include "FilterStateStore.h"
#include "ModuleCollection.h"
#include "ScanLed.h"

#include <Filter.h>
#include <FunctionRef.h>
#include <IBridge.h>
#include <IGraphAccess.h>
#include <IStorage.h>
#include <Lock.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

enum class StartReason
{
    PowerOn, // Also when the supply voltage was too low: the modules can have lost their state
    Restart, // The modules kept their state
};

using ChunkSinkFn = FunctionRef<bool(std::string_view chunk)>;

class Manager final : public IGraphAccess
{
public:
    Manager(IStorage& storage, IBridge& bridge) noexcept;

    void Start(StartReason reason) noexcept;
    void ProcessNext() noexcept;
    void Every100Ms() noexcept;

    DetectModulesResult DetectModules() noexcept;
    bool DescribeModules(ChunkSinkFn sendChunk) noexcept;
    std::string DescribeModulesNotAnswering() noexcept;
    UpdateModuleStatus UpdateModule(uint8_t address, std::optional<std::string_view> name, const std::vector<PinNameUpdate>& pinNames) noexcept;
    bool ForgetModule(uint8_t address) noexcept;
    void ForgetEverything() noexcept;

    CreateFilterResult CreateFilter(std::string_view name, std::string_view typeName, std::string_view connections, std::string_view settings = {}) noexcept;
    UpdateFilterResult UpdateFilter(std::string_view id, std::string_view name, std::string_view typeName, std::string_view connections, std::optional<std::string_view> settings = std::nullopt) noexcept;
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
    FilterStateStore m_filterStates;

    uint16_t m_tick = 0;
    ScanLed m_scanLed;

    std::unique_ptr<Filter> CreateAndConnectFilter(std::string_view id, std::string_view name, std::string_view typeName, std::string_view connections, std::string_view settings, CreateFilterResult& result, StartReason reason = StartReason::Restart) noexcept;
};
