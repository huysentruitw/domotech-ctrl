#include "RemoteKeyLearner.h"

#include <string>

RemoteKeyResult RemoteKeyLearner::Learn(const std::shared_ptr<Module>& module, std::optional<uint8_t> output, SaveFn save) noexcept
{
    if (m_learningModule.lock() != module)
        Stop();

    auto* irModule = PushButtonIrModule::TryCast(module.get());
    if (!irModule)
        return { .Status = RemoteKeyStatus::NoIrReceiver };

    m_learningModule = module;
    const auto result = TryLearn(*irModule, output, save);
    if (result.Status == RemoteKeyStatus::WaitingForKey)
        m_timeLeftIn100Ms = LearningTimeIn100Ms;
    else
        Stop();

    return result;
}

RemoteKeyResult RemoteKeyLearner::TryLearn(PushButtonIrModule& module, std::optional<uint8_t> output, SaveFn save) noexcept
{
    if (output && !module.HasRemoteKey(*output))
        return { .Status = RemoteKeyStatus::OutputOutOfRange };

    const auto learnedOutput = output ? output : module.FindFreeOutput();
    if (!learnedOutput)
        return { .Status = RemoteKeyStatus::TooManyKeys };

    const auto code = module.GetCapturedCode();
    if (!code)
    {
        module.StartLearning();
        return { .Status = RemoteKeyStatus::WaitingForKey };
    }

    if (const auto existing = module.FindRemoteKey(*code); existing && existing != learnedOutput)
        return { .Status = RemoteKeyStatus::AlreadyLearned, .Output = *existing };

    const auto previousCode = module.GetRemoteKey(*learnedOutput);
    module.SetRemoteKey(*learnedOutput, code);
    if (save())
        return { .Status = RemoteKeyStatus::NoError, .Output = *learnedOutput };

    module.SetRemoteKey(*learnedOutput, previousCode);
    module.RemoveUnusedOutputs();
    return { .Status = RemoteKeyStatus::FailedToStoreModules };
}

RemoteKeyStatus RemoteKeyLearner::Forget(Module& module, uint8_t output, SaveFn save) noexcept
{
    auto* irModule = PushButtonIrModule::TryCast(&module);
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
    if (save())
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
    const auto module = m_learningModule.lock();
    if (auto* irModule = PushButtonIrModule::TryCast(module.get()))
        irModule->StopLearning();

    m_learningModule.reset();
    m_timeLeftIn100Ms = 0;
}
