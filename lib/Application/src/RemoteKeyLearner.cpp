#include "RemoteKeyLearner.h"

#include <string>

namespace
{
    bool IsRemoteKeyOutput(const PushButtonIrModule& module, uint8_t output) noexcept
    {
        return output >= PushButtonIrModule::NumberOfButtons && output < module.GetPinCount(PinDirection::Output);
    }

    std::optional<uint8_t> FindFreeOutput(const PushButtonIrModule& module) noexcept
    {
        const auto& keys = module.GetRemoteKeys();
        for (uint8_t i = 0; i < PushButtonIrModule::MaxRemoteKeys; i++)
        {
            const uint8_t output = PushButtonIrModule::NumberOfButtons + i;
            if (i == keys.size() || (!keys[i] && !module.GetPin(PinDirection::Output, output).lock()->IsConnected()))
                return output;
        }

        return std::nullopt;
    }

    std::optional<IrCode> GetCode(const PushButtonIrModule& module, uint8_t output) noexcept
    {
        return IsRemoteKeyOutput(module, output) ? module.GetRemoteKeys()[output - PushButtonIrModule::NumberOfButtons] : std::nullopt;
    }
}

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
    if (output && !IsRemoteKeyOutput(module, *output))
        return { .Status = RemoteKeyStatus::OutputOutOfRange };

    const auto learnedOutput = output ? output : FindFreeOutput(module);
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

    const auto previousCode = GetCode(module, *learnedOutput);
    module.SetRemoteKey(*learnedOutput, code);
    if (save())
        return { .Status = RemoteKeyStatus::NoError, .Output = *learnedOutput };

    module.SetRemoteKey(*learnedOutput, previousCode);
    return { .Status = RemoteKeyStatus::FailedToStoreModules };
}

RemoteKeyStatus RemoteKeyLearner::Forget(Module& module, uint8_t output, SaveFn save) noexcept
{
    auto* irModule = PushButtonIrModule::TryCast(&module);
    if (!irModule)
        return RemoteKeyStatus::NoIrReceiver;

    if (!IsRemoteKeyOutput(*irModule, output))
        return RemoteKeyStatus::OutputOutOfRange;

    const auto pin = irModule->GetPin(PinDirection::Output, output).lock();
    if (pin->IsConnected())
        return RemoteKeyStatus::StillConnected;

    const auto previousCode = GetCode(*irModule, output);
    const std::string previousName(pin->GetName());
    pin->SetName({});
    irModule->SetRemoteKey(output, std::nullopt);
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
