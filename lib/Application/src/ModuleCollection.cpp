#include "ModuleCollection.h"

#include "NumberUtilities.h"

#include <IniReader.h>
#include <IniWriter.h>
#include <LockGuard.h>
#include <Modules/PushButtonIrModule.h>

#include <algorithm>
#include <cstdio>

namespace
{
    // "RemoteKey.6" -> 6
    std::optional<uint8_t> TryParseRemoteKeyOutput(std::string_view key) noexcept
    {
        constexpr std::string_view Prefix = "RemoteKey.";
        if (!key.starts_with(Prefix))
            return std::nullopt;

        const auto output = NumberUtilities::ParseInt(key.substr(Prefix.size()));
        return output && *output >= 0 && *output <= UINT8_MAX ? std::optional((uint8_t)*output) : std::nullopt;
    }

    // Also creates the output when there is no code (that is valid), so the filters connected to it can load
    void ApplyRemoteKey(Module& module, uint8_t output, std::string_view code) noexcept
    {
        if (auto* irModule = PushButtonIrModule::TryCast(&module))
            irModule->SetRemoteKey(output, IrCode::TryParse(code));
    }
}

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
    std::vector<std::pair<uint8_t, std::string>> pendingRemoteKeys;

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
        pendingRemoteKeys.clear();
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
        else if (const auto output = TryParseRemoteKeyOutput(key))
        {
            if (current)
                ApplyRemoteKey(*current, *output, value);
            else
                pendingRemoteKeys.emplace_back(*output, value);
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

        if (!current && type && address && initialData)
        {
            if (auto module = factory(type.value(), address.value(), initialData.value()))
            {
                current = module.get();
                applyModuleName(*current, pendingModuleName);
                current->TryApplySettings(pendingSettings);
                for (const auto& [output, code] : pendingRemoteKeys)
                    ApplyRemoteKey(*current, output, code);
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

    return SaveToFile();
}

bool ModuleCollection::Remove(uint8_t address) noexcept
{
    const auto it = std::find_if(m_modules.begin(), m_modules.end(), [&](const auto& module) { return module->GetAddress() == address; });
    if (it == m_modules.end())
        return false;

    m_modules.erase(it);
    return SaveToFile();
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

bool ModuleCollection::SaveToFile() const noexcept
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

        char key[16];
        if (const auto* irModule = PushButtonIrModule::TryCast(module.get()))
        {
            // Before the names of the pins, as these outputs only exist once the keys are loaded
            for (uint8_t output = PushButtonIrModule::NumberOfButtons; irModule->HasRemoteKey(output); output++)
            {
                const auto& code = irModule->GetRemoteKey(output);
                const int keyLength = snprintf(key, sizeof(key), "RemoteKey.%u", (unsigned)output);
                iniWriter.WriteKeyValue(std::string_view(key, keyLength), code ? code->Format() : std::string());
            }
        }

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

    if (SaveToFile())
        return UpdateModuleStatus::NoError;

    // In reverse, so a pin named twice in the same update gets its original name back
    for (size_t i = pins.size(); i-- > 0;)
        pins[i]->SetName(previousNames[i]);
    module->SetName(previousModuleName);
    module->TryApplySettings(previousSettings);

    return UpdateModuleStatus::FailedToStoreModules;
}

RemoteKeyResult ModuleCollection::LearnRemoteKey(uint8_t address, std::optional<uint8_t> output) noexcept
{
    const auto module = TryGetModuleByAddress(address);
    if (!module)
        return { .Status = RemoteKeyStatus::UnknownModule };

    auto* irModule = PushButtonIrModule::TryCast(module.get());
    if (!irModule)
        return { .Status = RemoteKeyStatus::NoIrReceiver };

    if (output && !irModule->HasRemoteKey(*output))
        return { .Status = RemoteKeyStatus::OutputOutOfRange };

    const auto learnedOutput = output ? output : irModule->FindFreeOutput();
    if (!learnedOutput)
        return { .Status = RemoteKeyStatus::TooManyKeys };

    const auto code = irModule->GetCapturedCode();
    if (!code)
    {
        irModule->StartLearning();
        return { .Status = RemoteKeyStatus::WaitingForKey };
    }

    irModule->StopLearning();

    if (const auto existing = irModule->FindRemoteKey(*code); existing && existing != learnedOutput)
        return { .Status = RemoteKeyStatus::AlreadyLearned, .Output = *existing };

    const auto previousCode = irModule->GetRemoteKey(*learnedOutput);
    irModule->SetRemoteKey(*learnedOutput, code);
    if (SaveToFile())
        return { .Status = RemoteKeyStatus::NoError, .Output = *learnedOutput };

    irModule->SetRemoteKey(*learnedOutput, previousCode);
    irModule->RemoveUnusedOutputs();
    return { .Status = RemoteKeyStatus::FailedToStoreModules };
}

void ModuleCollection::StopLearning(uint8_t address) noexcept
{
    const auto module = TryGetModuleByAddress(address);
    if (auto* irModule = PushButtonIrModule::TryCast(module.get()))
        irModule->StopLearning();
}

RemoteKeyStatus ModuleCollection::ForgetRemoteKey(uint8_t address, uint8_t output) noexcept
{
    const auto module = TryGetModuleByAddress(address);
    if (!module)
        return RemoteKeyStatus::UnknownModule;

    auto* irModule = PushButtonIrModule::TryCast(module.get());
    if (!irModule)
        return RemoteKeyStatus::NoIrReceiver;

    if (!irModule->HasRemoteKey(output))
        return RemoteKeyStatus::OutputOutOfRange;

    const auto pin = irModule->GetPin(PinDirection::Output, output).lock();
    if (pin->IsConnected())
        return RemoteKeyStatus::StillConnected;

    const auto previousCode = irModule->GetRemoteKey(output);
    const std::string previousName(pin->GetName());
    irModule->SetRemoteKey(output, std::nullopt);
    pin->SetName({});
    irModule->RemoveUnusedOutputs();
    if (SaveToFile())
        return RemoteKeyStatus::NoError;

    irModule->SetRemoteKey(output, previousCode);
    irModule->GetPin(PinDirection::Output, output).lock()->SetName(previousName);
    return RemoteKeyStatus::FailedToStoreModules;
}
