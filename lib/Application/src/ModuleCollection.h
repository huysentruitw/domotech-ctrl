#pragma once

#include <Bus.h>
#include <IStorage.h>
#include <Lock.h>
#include <Module.h>

#include <FunctionRef.h>

#include "PinNames.h"
#include "RemoteKeyResult.h"
#include "UpdateModuleStatus.h"

#include <functional>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

using ModuleFactoryFn = FunctionRef<std::unique_ptr<Module>(ModuleType /*type*/, uint8_t /*address*/, uint16_t /*initialData*/)>;

class ModuleCollection final
{
public:
    ModuleCollection(IStorage& storage, std::string_view fileName) noexcept;

    bool LoadFromFile(ModuleFactoryFn factory) noexcept;
    bool Add(std::vector<std::unique_ptr<Module>> modules) noexcept;
    bool Remove(uint8_t address) noexcept;
    void Clear() noexcept;

    size_t Count() const noexcept;
    std::shared_ptr<Module> TryGetModuleByAddress(uint8_t address) const noexcept;

    // E.g. "A11, A13", or "none" when all modules answer
    std::string DescribeNotAnswering() const noexcept;

    // Names (or, with an empty name, unnames) a module and its pins, applies settings and saves, all or nothing: on any
    // problem nothing changes. What is left out stays as it is.
    UpdateModuleStatus Update(uint8_t address, std::optional<std::string_view> moduleName, const std::vector<PinNameUpdate>& pinNames, std::string_view settings = {}) noexcept;

    // Learns the next key that is pressed on a remote control. To call until it no longer returns WaitingForKey. With an
    // output, the key replaces the one of that output.
    RemoteKeyResult LearnRemoteKey(uint8_t address, std::optional<uint8_t> output = std::nullopt) noexcept;
    void StopLearning(uint8_t address) noexcept;
    RemoteKeyStatus ForgetRemoteKey(uint8_t address, uint8_t output) noexcept;

    auto begin() const noexcept { return m_modules.begin(); }
    auto end() const noexcept { return m_modules.end(); }

private:
    IStorage& m_storage;
    std::string m_fileName;
    std::vector<std::shared_ptr<Module>> m_modules;

    bool SaveToFile() const noexcept;
};
