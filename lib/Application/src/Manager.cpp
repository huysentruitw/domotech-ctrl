#include "Manager.h"

#include "ConnectionsParser.h"

#include <FilterFactory.h>
#include <Filters/GroupFilter.h>
#include <IniWriter.h>
#include <LockGuard.h>
#include <ModuleFactory.h>
#include <ModuleScanner.h>

#include <algorithm>

#define MODULES_FILE_NAME "Modules.ini"
#define FILTERS_FILE_NAME "Filter.ini"

Manager::Manager(Bus& bus, IStorage& storage, IBridge& bridge, const ILocalClock& clock) noexcept
    : m_syncRoot(true)
    , m_bus(bus)
    , m_storage(storage)
    , m_bridge(bridge)
    , m_clock(clock)
    , m_modules(storage, MODULES_FILE_NAME)
    , m_filters(storage, FILTERS_FILE_NAME)
    , m_filterStates(storage)
{
}

void Manager::Start() noexcept
{
    LockGuard guard(m_syncRoot);

    m_modules.LoadFromFile(
        [&](ModuleType type, uint8_t address, uint16_t initialData)
        {
            return ModuleFactory::CreateModule(m_bus, type, address, initialData);
        });

    m_filters.LoadFromFile(
        [&](std::string_view id, std::string_view name, std::string_view typeName, std::string_view connections, std::string_view settings)
        {
            CreateFilterResult result{};
            auto filter = CreateAndConnectFilter(id, name, typeName, connections, settings, {}, result);

            if (result.Status == CreateFilterStatus::InvalidSettings)
                filter = CreateAndConnectFilter(id, name, typeName, connections, {}, {}, result);

            return filter;
        });

    LinkGroups();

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

    m_irCodeLearner.Every100Ms();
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

namespace
{
    // On a problem, some of the codes can be set already
    UpdateModuleStatus TrySetIrCodes(PushButtonIrModule& module, const std::vector<IrCodeUpdate>& updates) noexcept
    {
        for (const auto& update : updates)
        {
            const auto code = IrCode::TryParse(update.Code);
            if (!code || !PushButtonIrModule::IsIrCodeOutput(update.Output))
                return UpdateModuleStatus::InvalidIrCode;

            module.SetIrCode(update.Output, code);
        }

        // Only now, as codes can trade places
        return module.HasDuplicateIrCodes() ? UpdateModuleStatus::DuplicateIrCode : UpdateModuleStatus::NoError;
    }
}

UpdateModuleStatus Manager::UpdateModule(uint8_t address, std::optional<std::string_view> name, const std::vector<PinNameUpdate>& pinNames, std::string_view settings, const std::vector<IrCodeUpdate>& irCodes) noexcept
{
    LockGuard guard(m_syncRoot);

    if (irCodes.empty())
        return m_modules.Update(address, name, pinNames, settings);

    const auto module = m_modules.TryGetModuleByAddress(address);
    if (!module)
        return UpdateModuleStatus::UnknownModule;

    auto* irModule = PushButtonIrModule::TryCast(module.get());
    if (!irModule)
        return UpdateModuleStatus::NoIrReceiver;

    // More than a kilobyte, so not on the stack
    const auto previousCodes = std::make_unique<PushButtonIrModule::IrCodes>(irModule->GetIrCodes());

    auto status = TrySetIrCodes(*irModule, irCodes);
    if (status == UpdateModuleStatus::NoError)
        status = m_modules.Update(address, name, pinNames, settings); // Stores the codes too

    if (status != UpdateModuleStatus::NoError)
        irModule->SetIrCodes(*previousCodes);

    return status;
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

IrCodeResult Manager::LearnIrCode(uint8_t address, std::optional<uint8_t> output) noexcept
{
    LockGuard guard(m_syncRoot);

    const auto module = m_modules.TryGetModuleByAddress(address);
    if (!module)
        return { .Status = IrCodeStatus::UnknownModule };

    const auto result = m_irCodeLearner.Learn(module, output);
    if (result.Status == IrCodeStatus::NoError && !m_modules.SaveToFile())
        return { .Status = IrCodeStatus::FailedToStoreModules };

    return result;
}

IrCodeStatus Manager::ForgetIrCode(uint8_t address, uint8_t output) noexcept
{
    LockGuard guard(m_syncRoot);

    const auto module = m_modules.TryGetModuleByAddress(address);
    if (!module)
        return IrCodeStatus::UnknownModule;

    auto* irModule = PushButtonIrModule::TryCast(module.get());
    if (!irModule)
        return IrCodeStatus::NoIrReceiver;

    if (!irModule->HasIrCode(output))
        return IrCodeStatus::UnknownCode;

    const auto pin = irModule->GetPin(PinDirection::Output, output).lock();
    if (pin->IsConnected())
        return IrCodeStatus::StillConnected;

    pin->SetName({});
    irModule->SetIrCode(output, std::nullopt);
    return m_modules.SaveToFile() ? IrCodeStatus::NoError : IrCodeStatus::FailedToStoreModules;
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

CreateFilterResult Manager::CreateFilter(std::string_view name, std::string_view typeName, std::string_view connections, std::string_view settings, std::string_view members, std::string_view schedule) noexcept
{
    LockGuard guard(m_syncRoot);

    CreateFilterResult result{};
    auto filter = CreateAndConnectFilter(m_filters.GenerateUnusedId(), name, typeName, connections, settings, schedule, result);
    if (result.Status != CreateFilterStatus::NoError)
        return result;

    if (const auto status = TrySetMembers(*filter, members); status != CreateFilterStatus::NoError)
        return CreateFilterResult { .Status = status };

    auto storedFilter = m_filters.AddFilter(std::move(filter), connections);
    if (!storedFilter)
        return CreateFilterResult { .Status = CreateFilterStatus::FailedToStoreFilter };

    LinkGroups();

    m_bridge.RegisterAsDevice(storedFilter);
    return CreateFilterResult { .Status = CreateFilterStatus::NoError, .Id = storedFilter->GetId() };
}

namespace
{
    bool IsValidName(std::string_view name) noexcept
    {
        constexpr size_t MaxLength = 64;
        return !name.empty() && name.length() <= MaxLength
            && std::none_of(name.begin(), name.end(), [](char c) { return static_cast<unsigned char>(c) < 0x20; });
    }

    CreateFilterStatus TryConfigure(Filter& filter, std::string_view name, std::string_view settings, std::string_view schedule) noexcept
    {
        if (!IsValidName(name))
            return CreateFilterStatus::InvalidName;

        filter.SetName(name);

        if (!filter.TryApplySettings(settings))
            return CreateFilterStatus::InvalidSettings;

        if (!filter.TrySetSchedule(schedule))
            return filter.GetSchedule().GetValues().empty() ? CreateFilterStatus::ScheduleNotSupported : CreateFilterStatus::InvalidSchedule;

        return CreateFilterStatus::NoError;
    }
}

UpdateFilterResult Manager::UpdateFilter(std::string_view id, std::string_view name, std::string_view typeName, std::string_view connections, std::optional<std::string_view> settings, std::optional<std::string_view> members, std::optional<std::string_view> schedule) noexcept
{
    LockGuard guard(m_syncRoot);

    const auto filter = m_filters.TryGetFilterById(id);
    if (!filter)
        return { .Status = UpdateFilterStatus::UnknownFilter };

    if (!typeName.empty() && typeName != GetFilterTypeName(filter->GetType()))
        return { .Status = UpdateFilterStatus::TypeMismatch };

    // Checks and stores the change with a replacement that is never connected. The filter itself only changes when all of
    // that worked, and keeps its state
    const auto replacement = FilterFactory::TryCreateFilter(filter->GetType(), id);
    UpdateFilterResult result { .Status = UpdateFilterStatus::InvalidReplacement };
    result.Replacement.Status = TryConfigure(*replacement,
        name.empty() ? std::string_view(filter->GetName()) : name,
        settings ? *settings : filter->FormatSettings(),
        schedule ? *schedule : filter->GetSchedule().Format());
    if (result.Replacement.Status != CreateFilterStatus::NoError)
        return result;

    const auto newConnections = TryResolveConnections(*filter, connections, result.Replacement);
    if (!newConnections)
        return result;

    // Members it keeps are not checked: one that no longer exists must not stop every other change
    if (members)
        result.Replacement.Status = TrySetMembers(*replacement, *members);
    else
        replacement->TrySetMembers(filter->FormatMembers());

    if (result.Replacement.Status != CreateFilterStatus::NoError)
        return result;

    CreateFilterResult ignored{};
    const auto oldConnections = TryResolveConnections(*filter, m_filters.ReadConnections(id), ignored);

    if (!m_filters.UpdateInFile(*replacement, connections))
        return { .Status = UpdateFilterStatus::FailedToStoreFilter };

    // Before connecting: an input that is already on counts as a pulse
    TryConfigure(*filter, replacement->GetName(), replacement->FormatSettings(), replacement->GetSchedule().Format());

    // The old ones first, or a moving shutter could switch on both of its relays when its outputs are swapped
    for (const auto& connection : oldConnections.value_or(PinConnections {}))
    {
        if (std::find(newConnections->begin(), newConnections->end(), connection) == newConnections->end())
            Pin::Disconnect(connection.first, connection.second);
    }

    for (const auto& [inputPin, outputPin] : *newConnections)
        Pin::Connect(inputPin, outputPin); // Does nothing when they are connected already

    // Only a group has members
    if (filter->GetMembers() != replacement->GetMembers())
    {
        filter->TrySetMembers(replacement->FormatMembers());
        static_cast<GroupFilter&>(*filter).UnlinkMembers();
        LinkGroups();
    }

    m_bridge.RegisterAsDevice(filter);
    return { .Status = UpdateFilterStatus::NoError };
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

CreateFilterStatus Manager::TrySetMembers(Filter& filter, std::string_view members) const noexcept
{
    if (!filter.TrySetMembers(members))
        return CreateFilterStatus::MembersNotSupported;

    const auto types = filter.GetMemberTypes();
    for (const auto& id : filter.GetMembers())
    {
        const auto member = m_filters.TryGetFilterById(id);
        if (!member || std::find(types.begin(), types.end(), member->GetType()) == types.end())
            return CreateFilterStatus::InvalidMember;
    }

    return CreateFilterStatus::NoError;
}

void Manager::LinkGroups() noexcept
{
    for (const auto& filter : m_filters)
    {
        if (filter->GetType() != FilterType::Group)
            continue;

        auto& group = static_cast<GroupFilter&>(*filter);
        for (const auto& id : group.GetMembers())
        {
            if (const auto member = m_filters.TryGetFilterById(id))
                group.LinkMember(*member);
        }
    }
}

std::unique_ptr<Filter> Manager::CreateAndConnectFilter(std::string_view id, std::string_view name, std::string_view typeName, std::string_view connections, std::string_view settings, std::string_view schedule, CreateFilterResult& result) noexcept
{
    auto filter = FilterFactory::TryCreateFilterByTypeName(typeName, id, &m_filterStates, &m_clock);
    result = { .Status = filter ? TryConfigure(*filter, name, settings, schedule) : CreateFilterStatus::UnknownFilterType };
    if (result.Status != CreateFilterStatus::NoError)
        return nullptr;

    const auto pinConnections = TryResolveConnections(*filter, connections, result);
    if (!pinConnections)
        return nullptr;

    for (const auto& [inputPin, outputPin] : *pinConnections)
        Pin::Connect(inputPin, outputPin);

    return filter;
}

std::optional<Manager::PinConnections> Manager::TryResolveConnections(const Filter& filter, std::string_view connections, CreateFilterResult& result) const noexcept
{
    const auto fail = [&](CreateFilterStatus status, std::optional<size_t> failedAtMappingIndex = std::nullopt)
    {
        result.Status = status;
        result.FailedAtMappingIndex = failedAtMappingIndex;
        return std::nullopt;
    };

    const auto mappings = TryParseConnections<MaxConnectionsPerFilter>(connections);
    if (!mappings)
        return fail(CreateFilterStatus::FailedToParseConnections);

    PinConnections pinConnections;
    pinConnections.reserve((*mappings).Count());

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
            ? std::make_pair(filterPin, remotePin)
            : std::make_pair(remotePin, filterPin);

        const bool isDuplicate = std::find(pinConnections.begin(), pinConnections.end(), connection) != pinConnections.end();
        if (isDuplicate || filterPin->GetState().index() != remotePin->GetState().index())
            return fail(CreateFilterStatus::PinConnectionFailed, i);

        pinConnections.push_back(connection);
    }

    return pinConnections;
}
