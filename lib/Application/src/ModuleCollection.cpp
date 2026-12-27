#include "ModuleCollection.h"

#include "NumberUtilities.h"

#include <IniReader.h>
#include <IniWriter.h>
#include <LockGuard.h>

#include <algorithm>
#include <cstdio>

ModuleCollection::ModuleCollection(IStorage& storage, std::string_view fileName) noexcept
    : m_storage(storage)
    , m_fileName(fileName)
{
}

bool ModuleCollection::LoadFromFile(ModuleFactoryFn factory) noexcept
{
    IniReader iniReader;

    std::optional<ModuleType> type;
    std::optional<uint8_t> address;
    std::optional<uint16_t> initialData;

    // Names and settings can only be applied once the module exists, which is as soon as type, address and initial data are known
    Module* current = nullptr;
    std::string pendingModuleName;
    std::string pendingSettings;
    std::vector<std::pair<PinNameKey, std::string>> pendingPinNames;
    std::vector<std::pair<std::string, std::string>> pendingStoredData;

    auto applyModuleName = [](Module& module, std::string_view name)
    {
        if (IsValidPinName(name))
            module.SetName(name);
    };

    auto applyPinName = [](Module& module, PinNameKey key, std::string_view name)
    {
        if (const auto pin = module.GetPin(key.Direction, key.Index).lock(); pin && IsValidPinName(name))
            pin->SetName(name);
    };

    iniReader.OnSection([&](std::string_view section)
    {
        type = std::nullopt;
        address = std::nullopt;
        initialData = std::nullopt;
        current = nullptr;
        pendingModuleName.clear();
        pendingSettings.clear();
        pendingPinNames.clear();
        pendingStoredData.clear();
    });

    std::vector<std::unique_ptr<Module>> modules;
    iniReader.OnKeyValue([&](std::string_view section, std::string_view key, std::string_view value)
    {
        if (section != "Module")
            return;

        if (key == "Type") type = GetModuleType(value);
        else if (key == "Address") address = NumberUtilities::ParseInt(value);
        else if (key == "InitialData") initialData = NumberUtilities::ParseInt(value, 16);
        else if (key == "Name")
        {
            if (current)
                applyModuleName(*current, value);
            else
                pendingModuleName = value;
            return;
        }
        else if (key == "Settings")
        {
            // When this firmware cannot use them, the module keeps the defaults
            if (current)
                current->TryApplySettings(value);
            else
                pendingSettings = value;
            return;
        }
        else if (const auto pinNameKey = TryParsePinNameKey(key))
        {
            if (current)
                applyPinName(*current, *pinNameKey, value);
            else
                pendingPinNames.emplace_back(*pinNameKey, value);
            return;
        }
        else
        {
            if (current)
                current->TryLoadStoredData(key, value);
            else
                pendingStoredData.emplace_back(key, value);
            return;
        }

        if (!current && type && address && initialData)
        {
            if (auto module = factory(type.value(), address.value(), initialData.value()))
            {
                current = module.get();
                applyModuleName(*current, pendingModuleName);
                current->TryApplySettings(pendingSettings);
                for (const auto& [storedKey, storedValue] : pendingStoredData)
                    current->TryLoadStoredData(storedKey, storedValue);
                for (const auto& [pinNameKey, name] : pendingPinNames)
                    applyPinName(*current, pinNameKey, name);
                modules.push_back(std::move(module));
            }
        }
    });

    if (!m_storage.ReadFileInChunks(
        m_fileName,
        [&](const char* chunk, size_t chunkSize)
        {
            iniReader.Feed(chunk, chunkSize);
            return true;
        }))
    {
        return false;
    }

    iniReader.Finalize();

    m_modules.assign(
        std::make_move_iterator(modules.begin()),
        std::make_move_iterator(modules.end()));

    return true;
}

bool ModuleCollection::Add(std::vector<std::unique_ptr<Module>> modules) noexcept
{
    m_modules.insert(
        m_modules.end(),
        std::make_move_iterator(modules.begin()),
        std::make_move_iterator(modules.end()));

    return Save();
}

bool ModuleCollection::Remove(uint8_t address) noexcept
{
    const auto it = std::find_if(m_modules.begin(), m_modules.end(), [&](const auto& module) { return module->GetAddress() == address; });
    if (it == m_modules.end())
        return false;

    m_modules.erase(it);
    return Save();
}

void ModuleCollection::Clear() noexcept
{
    m_storage.RemoveFile(m_fileName); // ignore result
    m_modules.clear();
}

size_t ModuleCollection::Count() const noexcept
{
    return m_modules.size();
}

std::shared_ptr<Module> ModuleCollection::TryGetModuleByAddress(uint8_t address) const noexcept
{
    for (const auto& module : m_modules)
    {
        if (module->GetAddress() == address)
            return module;
    }

    return nullptr;
}

std::string ModuleCollection::DescribeNotAnswering() const noexcept
{
    std::string ids;
    for (const auto& module : m_modules)
    {
        if (!module->IsAnswering())
            ids.append(ids.empty() ? "" : ", ").append(module->GetId());
    }

    return ids.empty() ? "none" : ids;
}

bool ModuleCollection::Save() const noexcept
{
    IniWriter iniWriter;

    for (const auto& module : m_modules)
    {
        iniWriter.WriteSection("Module");
        iniWriter.WriteKeyValue("Type", GetModuleTypeName(module->GetType()));
        iniWriter.WriteKeyValue("Address", std::to_string(module->GetAddress()));
        iniWriter.WriteKeyValue("InitialData", NumberUtilities::ToHex4(module->GenerateInitialData()));
        if (!module->GetName().empty())
            iniWriter.WriteKeyValue("Name", module->GetName());
        if (const auto settings = module->FormatSettings(); !settings.empty())
            iniWriter.WriteKeyValue("Settings", settings);

        module->WriteStoredData(iniWriter);

        char key[16];
        for (const auto direction : { PinDirection::Input, PinDirection::Output })
        {
            for (size_t i = 0; i < module->GetPinCount(direction); i++)
            {
                const auto pin = module->GetPin(direction, i).lock();
                if (!pin || pin->GetName().empty())
                    continue;

                const int keyLength = snprintf(key, sizeof(key), "%s.%u", direction == PinDirection::Input ? "Input" : "Output", (unsigned)i);
                iniWriter.WriteKeyValue(std::string_view(key, keyLength), pin->GetName());
            }
        }
    }

    return m_storage.WriteFile(m_fileName, iniWriter.GetContent());
}

UpdateModuleStatus ModuleCollection::Update(uint8_t address, std::optional<std::string_view> moduleName, const std::vector<PinNameUpdate>& pinNames, std::string_view settings) noexcept
{
    const auto module = TryGetModuleByAddress(address);
    if (!module)
        return UpdateModuleStatus::UnknownModule;

    // Validate everything before changing anything
    if (moduleName && !IsValidPinName(*moduleName))
        return UpdateModuleStatus::InvalidModuleName;

    std::vector<std::shared_ptr<Pin>> pins;
    pins.reserve(pinNames.size());
    for (const auto& update : pinNames)
    {
        auto pin = module->GetPin(update.Direction, update.Index).lock();
        if (!pin)
            return UpdateModuleStatus::PinIndexOutOfRange;

        if (!IsValidPinName(update.Name))
            return UpdateModuleStatus::InvalidPinName;

        pins.push_back(std::move(pin));
    }

    // Last, as this applies them too
    const std::string previousSettings = module->FormatSettings();
    if (!module->TryApplySettings(settings))
        return UpdateModuleStatus::InvalidSettings;

    const std::string previousModuleName(module->GetName());
    if (moduleName)
        module->SetName(*moduleName);

    std::vector<std::string> previousNames;
    previousNames.reserve(pins.size());
    for (size_t i = 0; i < pins.size(); i++)
    {
        previousNames.emplace_back(pins[i]->GetName());
        pins[i]->SetName(pinNames[i].Name);
    }

    if (Save())
        return UpdateModuleStatus::NoError;

    // In reverse, so a pin named twice in the same update gets its original name back
    for (size_t i = pins.size(); i-- > 0;)
        pins[i]->SetName(previousNames[i]);
    module->SetName(previousModuleName);
    module->TryApplySettings(previousSettings);

    return UpdateModuleStatus::FailedToStoreModules;
}
