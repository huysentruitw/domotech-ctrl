#pragma once

#include "CreateFilterResult.h"
#include "DetectModulesResult.h"
#include "RemoveFilterStatus.h"
#include "UpdateFilterResult.h"
#include "FilterCollection.h"
#include "FilterStateStore.h"
#include "IrCodeLearner.h"
#include "IrCodeUpdate.h"
#include "ModuleCollection.h"
#include "ScanLed.h"

#include <Filter.h>
#include <FunctionRef.h>
#include <IBridge.h>
#include <IGraphAccess.h>
#include <ILocalClock.h>
#include <IStorage.h>
#include <Lock.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using ChunkSinkFn = FunctionRef<bool(std::string_view chunk)>;

class Manager final : public IGraphAccess
{
public:
    Manager(Bus& bus, IStorage& storage, IBridge& bridge, const ILocalClock& clock) noexcept;

    void Start() noexcept;
    void ProcessNext() noexcept;
    void Every100Ms() noexcept;

    DetectModulesResult DetectModules() noexcept;
    bool DescribeModules(ChunkSinkFn sendChunk) noexcept;
    std::string DescribeModulesNotAnswering() noexcept;
    // All or nothing. What is left out stays as it is, also the other IR codes
    UpdateModuleStatus UpdateModule(uint8_t address, std::optional<std::string_view> name, const std::vector<PinNameUpdate>& pinNames, std::string_view settings = {}, const std::vector<IrCodeUpdate>& irCodes = {}) noexcept;
    bool ForgetModule(uint8_t address) noexcept;
    IrCodeResult LearnIrCode(uint8_t address, std::optional<uint8_t> output = std::nullopt) noexcept;
    IrCodeStatus ForgetIrCode(uint8_t address, uint8_t output) noexcept;
    void ForgetEverything() noexcept;

    CreateFilterResult CreateFilter(std::string_view name, std::string_view typeName, std::string_view connections, std::string_view settings = {}, std::string_view members = {}, std::string_view schedule = {}) noexcept;
    UpdateFilterResult UpdateFilter(std::string_view id, std::string_view name, std::string_view typeName, std::string_view connections, std::optional<std::string_view> settings = std::nullopt, std::optional<std::string_view> members = std::nullopt, std::optional<std::string_view> schedule = std::nullopt) noexcept;
    RemoveFilterStatus RemoveFilter(std::string_view id) noexcept;

    void RunWithGraphLocked(FunctionRef<void()> action) noexcept override;

private:
    Lock m_syncRoot;
    Bus& m_bus;
    IStorage& m_storage;
    IBridge& m_bridge;
    const ILocalClock& m_clock;
    ModuleCollection m_modules;
    IrCodeLearner m_irCodeLearner;
    FilterCollection m_filters;
    FilterStateStore m_filterStates;

    uint16_t m_tick = 0;
    ScanLed m_scanLed;

    std::unique_ptr<Filter> CreateAndConnectFilter(std::string_view id, std::string_view name, std::string_view typeName, std::string_view connections, std::string_view settings, std::optional<std::string_view> members, std::string_view schedule, CreateFilterResult& result) noexcept;
    CreateFilterStatus TryConfigure(Filter& filter, std::string_view name, std::string_view settings, std::optional<std::string_view> members, std::string_view schedule) const noexcept;
    std::optional<PinConnections> TryResolveConnections(const Filter& filter, std::string_view connections, CreateFilterResult& result) const noexcept;
    CreateFilterStatus TrySetMembers(Filter& filter, std::string_view members) const noexcept;
    void LinkGroups() noexcept;
};
