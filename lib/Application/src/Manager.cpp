#include "Manager.h"

#include "ConnectionsParser.h"

#include <FilterFactory.h>
#include <IniWriter.h>
#include <LockGuard.h>
#include <ModuleFactory.h>
#include <ModuleScanner.h>

#include <algorithm>

#define MODULES_FILE_NAME "Modules.ini"
#define FILTERS_FILE_NAME "Filter.ini"

Manager::Manager(IStorage& storage, IBridge& bridge) noexcept
    : m_syncRoot(true)
    , m_storage(storage)
    , m_bridge(bridge)
    , m_busDriver()
    , m_bus(m_busDriver)
    , m_modules(storage, MODULES_FILE_NAME)
    , m_filters(storage, FILTERS_FILE_NAME)
    , m_filterStates(storage)
{
}

void Manager::Start() noexcept
{
    LockGuard guard(m_syncRoot);

    m_busDriver.Init();

    m_modules.LoadFromFile(
        [&](ModuleType type, uint8_t address, uint16_t initialData)
        {
            return ModuleFactory::CreateModule(m_bus, type, address, initialData);
        });

    m_filters.LoadFromFile(
        [&](std::string_view id, std::string_view name, std::string_view typeName, std::string_view connections, std::string_view settings)
        {
            CreateFilterResult result{};
            auto filter = CreateAndConnectFilter(id, name, typeName, connections, settings, result);

            if (result.Status == CreateFilterStatus::InvalidSettings)
                filter = CreateAndConnectFilter(id, name, typeName, connections, {}, result);

            return filter;
        });

    for (auto& filter : m_filters)
        m_bridge.RegisterAsDevice(filter);
}

void Manager::RunWithGraphLocked(FunctionRef<void()> action) noexcept
{
    LockGuard guard(m_syncRoot);
    action();
}

void Manager::ProcessNext() noexcept
{
    if (m_tick % 8 == 0)
        m_scanLed.Toggle();

    LockGuard guard(m_syncRoot);
    for (const auto& module : m_modules)
        module->Tick(m_tick);

    m_tick++;
}

void Manager::Every100Ms() noexcept
{
    LockGuard guard(m_syncRoot);
    for (const auto& filter : m_filters)
        filter->Every100Ms();
}

DetectModulesResult Manager::DetectModules() noexcept
{
    LockGuard guard(m_syncRoot); // Prevent ProcessNext to interrupt this scanning process 

    ModuleScanner scanner(m_bus);
    auto detectedModules = scanner.DetectModules(
        [&](uint8_t address) { return m_modules.TryGetModuleByAddress(address) != nullptr; });

    const auto numberOfDetectedModules = detectedModules.size();
    m_modules.Add(std::move(detectedModules));

    return { .NumberOfDetectedModules = numberOfDetectedModules };
}

bool Manager::DescribeModules(ChunkSinkFn sendChunk) noexcept
{
    // Take a snapshot of the modules, so the lock can be released while sending
    std::vector<std::shared_ptr<Module>> modules;
    {
        LockGuard guard(m_syncRoot);
        modules.assign(m_modules.begin(), m_modules.end());
    }

    bool first = true;
    for (const auto& module : modules)
    {
        IniWriter iniWriter;
        {
            LockGuard guard(m_syncRoot);
            module->WriteDescriptor(iniWriter);
        }

        if ((!first && !sendChunk("\n")) || !sendChunk(iniWriter.GetContent()))
            return false;

        first = false;
    }

    return true;
}

std::string Manager::DescribeModulesNotAnswering() noexcept
{
    LockGuard guard(m_syncRoot);
    return m_modules.DescribeNotAnswering();
}

UpdateModuleStatus Manager::UpdateModule(uint8_t address, std::optional<std::string_view> name, const std::vector<PinNameUpdate>& pinNames) noexcept
{
    LockGuard guard(m_syncRoot);
    return m_modules.SetNames(address, name, pinNames);
}

bool Manager::ForgetModule(uint8_t address) noexcept
{
    LockGuard guard(m_syncRoot);

    if (!m_modules.TryGetModuleByAddress(address))
        return false;

    for (const auto& filter : m_filters.RemoveFiltersConnectedTo(address))
    {
        m_bridge.UnregisterAsDevice(filter);
        m_filterStates.RemoveState(filter->GetId());
    }

    return m_modules.Remove(address);
}

void Manager::ForgetEverything() noexcept
{
    LockGuard guard(m_syncRoot);

    for (const auto& filter : m_filters)
    {
        m_bridge.UnregisterAsDevice(filter);
        m_filterStates.RemoveState(filter->GetId());
    }

    m_filters.Clear();
    m_modules.Clear();
}

CreateFilterResult Manager::CreateFilter(std::string_view name, std::string_view typeName, std::string_view connections, std::string_view settings) noexcept
{
    LockGuard guard(m_syncRoot);

    CreateFilterResult result{};
    auto filter = CreateAndConnectFilter(m_filters.GenerateUnusedId(), name, typeName, connections, settings, result);
    if (result.Status != CreateFilterStatus::NoError)
        return result;

    auto storedFilter = m_filters.AddFilter(std::move(filter), connections);
    if (!storedFilter)
        return CreateFilterResult { .Status = CreateFilterStatus::FailedToStoreFilter };

    m_bridge.RegisterAsDevice(storedFilter);
    return CreateFilterResult { .Status = CreateFilterStatus::NoError, .Id = storedFilter->GetId() };
}

namespace
{
    // Outputs first: resetting the inputs afterwards then cannot ripple through to the pins on the other side
    std::vector<PinConnection> GetConnections(const Node& node) noexcept
    {
        std::vector<PinConnection> connections;

        for (const auto direction : { PinDirection::Output, PinDirection::Input })
        {
            for (size_t i = 0; i < node.GetPinCount(direction); i++)
            {
                const auto pin = node.GetPin(direction, i).lock();
                if (!pin)
                    continue;

                for (const auto& connectedPin : pin->GetConnectedPins())
                {
                    if (const auto otherPin = connectedPin.lock())
                        connections.push_back(direction == PinDirection::Input ? PinConnection { pin, otherPin } : PinConnection { otherPin, pin });
                }
            }
        }

        return connections;
    }

    void Disconnect(const std::vector<PinConnection>& connections) noexcept
    {
        for (const auto& connection : connections)
            Pin::Disconnect(connection.Input, connection.Output);
    }

    bool IsValidName(std::string_view name) noexcept
    {
        constexpr size_t MaxLength = 64;
        return !name.empty() && name.length() <= MaxLength
            && std::none_of(name.begin(), name.end(), [](char c) { return static_cast<unsigned char>(c) < 0x20; });
    }
}

UpdateFilterResult Manager::UpdateFilter(std::string_view id, std::string_view name, std::string_view typeName, std::string_view connections, std::optional<std::string_view> settings) noexcept
{
    LockGuard guard(m_syncRoot);

    // Keeps the existing filter, and so `id` when it points into it, alive until the end
    const auto existing = m_filters.TryGetFilterById(id);
    if (!existing)
        return { .Status = UpdateFilterStatus::UnknownFilter };

    const std::string_view existingTypeName = GetFilterTypeName(existing->GetType());
    if (!typeName.empty() && typeName != existingTypeName)
        return { .Status = UpdateFilterStatus::TypeMismatch };

    const std::string previousName = existing->GetName();
    const std::string previousSettings = existing->FormatSettings();
    const std::string newName(name.empty() ? previousName : name);

    if (!IsValidName(newName))
        return { .Status = UpdateFilterStatus::InvalidReplacement, .Replacement = { .Status = CreateFilterStatus::InvalidName } };

    if (settings && !existing->TryReplaceSettings(*settings))
        return { .Status = UpdateFilterStatus::InvalidReplacement, .Replacement = { .Status = CreateFilterStatus::InvalidSettings } };

    // The filter itself stays, so it keeps its state. The new connections are added before the old ones are removed, so
    // a module that stays connected does not notice the update
    UpdateFilterResult result { .Status = UpdateFilterStatus::NoError };
    const auto changes = AddConnections(*existing, connections, result.Replacement);
    if (!changes)
    {
        existing->TryReplaceSettings(previousSettings);
        result.Status = UpdateFilterStatus::InvalidReplacement;
        return result;
    }

    existing->SetName(newName);

    if (!m_filters.StoreFilter(*existing, connections))
    {
        Disconnect(changes->Added);
        existing->SetName(previousName);
        existing->TryReplaceSettings(previousSettings);
        result.Status = UpdateFilterStatus::FailedToStoreFilter;
        return result;
    }

    // Also disconnects the Home Assistant device, which is replaced to pick up the new name and settings
    Disconnect(changes->Obsolete);
    m_bridge.RegisterAsDevice(existing);
    return result;
}

RemoveFilterStatus Manager::RemoveFilter(std::string_view id) noexcept
{
    LockGuard guard(m_syncRoot);

    // Held until the bridge has let go of it; dropping the last reference destroys the
    // filter's pins, which disconnects them from the module pins they were connected to
    const auto filter = m_filters.TryGetFilterById(id);
    if (!filter)
        return RemoveFilterStatus::UnknownFilter;

    const bool stored = m_filters.RemoveFilter(id);
    m_bridge.UnregisterAsDevice(filter);
    m_filterStates.RemoveState(filter->GetId());

    return stored ? RemoveFilterStatus::NoError : RemoveFilterStatus::FailedToStoreFilters;
}

std::unique_ptr<Filter> Manager::CreateAndConnectFilter(std::string_view id, std::string_view name, std::string_view typeName, std::string_view connections, std::string_view settings, CreateFilterResult& result) noexcept
{
    auto fail = [&](CreateFilterStatus status) -> std::unique_ptr<Filter>
    {
        result.Status = status;
        return nullptr;
    };

    if (!IsValidName(name))
        return fail(CreateFilterStatus::InvalidName);

    auto filter = FilterFactory::TryCreateFilterByTypeName(typeName, id, &m_filterStates);
    if (filter == nullptr)
        return fail(CreateFilterStatus::UnknownFilterType);

    filter->SetName(name);

    if (!filter->TryApplySettings(settings))
        return fail(CreateFilterStatus::InvalidSettings);

    if (!AddConnections(*filter, connections, result))
        return nullptr;

    result.Status = CreateFilterStatus::NoError;
    return filter;
}

std::optional<Manager::ConnectionChanges> Manager::AddConnections(const Filter& filter, std::string_view connections, CreateFilterResult& result) noexcept
{
    ConnectionChanges changes { .Added = {}, .Obsolete = GetConnections(filter) };
    auto fail = [&](CreateFilterStatus status, std::optional<size_t> failedAtMappingIndex = std::nullopt) -> std::optional<ConnectionChanges>
    {
        result.Status = status;
        result.FailedAtMappingIndex = failedAtMappingIndex;
        Disconnect(changes.Added);
        return std::nullopt;
    };

    const auto mappings = TryParseConnections<MaxConnectionsPerFilter>(connections);
    if (!mappings)
        return fail(CreateFilterStatus::FailedToParseConnections);

    for (size_t i = 0; i < (*mappings).Count(); i++)
    {
        const auto& mapping = (*mappings)[i];

        if (mapping.LocalPin.Direction == mapping.RemotePin.Direction)
            return fail(CreateFilterStatus::PinDirectionsMismatch, i);

        const auto remoteModule = m_modules.TryGetModuleByAddress(mapping.RemoteModule.Address);
        if (remoteModule == nullptr)
            return fail(CreateFilterStatus::UnknownRemoteModule, i);

        const auto filterPin = filter.GetPin(mapping.LocalPin.Direction, mapping.LocalPin.Index).lock();
        if (!filterPin)
            return fail(CreateFilterStatus::LocalPinIndexOutOfRange, i);

        const auto remotePin = remoteModule->GetPin(mapping.RemotePin.Direction, mapping.RemotePin.Index).lock();
        if (!remotePin)
            return fail(CreateFilterStatus::RemotePinIndexOutOfRange, i);

        const auto connection = mapping.LocalPin.Direction == PinDirection::Input
            ? PinConnection { filterPin, remotePin }
            : PinConnection { remotePin, filterPin };

        if (std::erase(changes.Obsolete, connection) > 0)
            continue; // Connected already, and stays that way

        if (!Pin::Connect(connection.Input, connection.Output))
            return fail(CreateFilterStatus::PinConnectionFailed, i);

        changes.Added.push_back(connection);
    }

    return changes;
}
