#include "RemoteKeyLearner.h"

#include <Modules/PushButtonIrModule.h>

#include <string>

RemoteKeyLearner::RemoteKeyLearner(ModuleCollection& modules) noexcept
    : m_modules(modules)
{
}

RemoteKeyResult RemoteKeyLearner::Learn(uint8_t address, std::optional<uint8_t> output) noexcept
{
    if (address != m_address)
        Stop();

    const auto result = TryLearn(address, output);
    m_address = address;
    m_timeLeftIn100Ms = result.Status == RemoteKeyStatus::WaitingForKey ? LearningTimeIn100Ms : 0;
    return result;
}

RemoteKeyResult RemoteKeyLearner::TryLearn(uint8_t address, std::optional<uint8_t> output) noexcept
{
    const auto module = m_modules.TryGetModuleByAddress(address);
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
    if (m_modules.Save())
        return { .Status = RemoteKeyStatus::NoError, .Output = *learnedOutput };

    irModule->SetRemoteKey(*learnedOutput, previousCode);
    irModule->RemoveUnusedOutputs();
    return { .Status = RemoteKeyStatus::FailedToStoreModules };
}

RemoteKeyStatus RemoteKeyLearner::Forget(uint8_t address, uint8_t output) noexcept
{
    const auto module = m_modules.TryGetModuleByAddress(address);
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
    if (m_modules.Save())
        return RemoteKeyStatus::NoError;

    irModule->SetRemoteKey(output, previousCode);
    irModule->GetPin(PinDirection::Output, output).lock()->SetName(previousName);
    return RemoteKeyStatus::FailedToStoreModules;
}

void RemoteKeyLearner::Every100Ms() noexcept
{
    if (m_timeLeftIn100Ms > 0 && --m_timeLeftIn100Ms == 0)
        Stop();
}

void RemoteKeyLearner::Stop() noexcept
{
    const auto module = m_modules.TryGetModuleByAddress(m_address);
    if (auto* irModule = PushButtonIrModule::TryCast(module.get()))
        irModule->StopLearning();
}
