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

using ChunkSinkFn = FunctionRef<bool(std::string_view chunk)>;

class Manager final : public IGraphAccess
{
public:
    Manager(IStorage& storage, IBridge& bridge) noexcept;

    void Start() noexcept;
    void ProcessNext() noexcept;
    void Every100Ms() noexcept;

    DetectModulesResult DetectModules() noexcept;
    bool DescribeModules(ChunkSinkFn sendChunk) noexcept;
    std::string DescribeModulesNotAnswering() noexcept;
    UpdateModuleStatus UpdateModule(uint8_t address, std::optional<std::string_view> name, const std::vector<PinNameUpdate>& pinNames, std::string_view settings = {}) noexcept;
    bool ForgetModule(uint8_t address) noexcept;

    // The module only learns while this is called again within a few seconds
    RemoteKeyResult LearnRemoteKey(uint8_t address, std::optional<uint8_t> output = std::nullopt) noexcept;
    RemoteKeyStatus ForgetRemoteKey(uint8_t address, uint8_t output) noexcept;

    void ForgetEverything() noexcept;

    CreateFilterResult CreateFilter(std::string_view name, std::string_view typeName, std::string_view connections, std::string_view settings = {}, std::string_view members = {}) noexcept;
    UpdateFilterResult UpdateFilter(std::string_view id, std::string_view name, std::string_view typeName, std::string_view connections, std::optional<std::string_view> settings = std::nullopt, std::optional<std::string_view> members = std::nullopt) noexcept;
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

    static constexpr uint8_t LearningTimeIn100Ms = 5 * 10;
    uint8_t m_learningAddress = 0;
    uint8_t m_learningTimeLeftIn100Ms = 0; // 0 when no module is learning

    uint16_t m_tick = 0;
    ScanLed m_scanLed;

    std::unique_ptr<Filter> CreateAndConnectFilter(std::string_view id, std::string_view name, std::string_view typeName, std::string_view connections, std::string_view settings, CreateFilterResult& result) noexcept;
    CreateFilterStatus TrySetMembers(Filter& filter, std::string_view members) const noexcept;
    void LinkGroups() noexcept;
};
