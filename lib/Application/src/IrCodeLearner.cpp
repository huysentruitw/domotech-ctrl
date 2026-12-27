#include "IrCodeLearner.h"

namespace
{
    std::optional<uint8_t> FindFreeOutput(const PushButtonIrModule& module) noexcept
    {
        for (uint8_t output = PushButtonIrModule::NumberOfButtons; output < module.GetPinCount(PinDirection::Output); output++)
        {
            if (!module.HasIrCode(output))
                return output;
        }

        return std::nullopt;
    }
}

IrCodeResult IrCodeLearner::Learn(const std::shared_ptr<Module>& module, std::optional<uint8_t> output) noexcept
{
    if (m_learningModule.lock() != module)
        Stop();

    auto* irModule = PushButtonIrModule::TryCast(module.get());
    if (!irModule)
        return { .Status = IrCodeStatus::NoIrReceiver };

    m_learningModule = module;
    const auto result = TryLearn(*irModule, output);
    if (result.Status == IrCodeStatus::WaitingForCode)
        m_timeLeftIn100Ms = LearningTimeIn100Ms;
    else
        Stop();

    return result;
}

IrCodeResult IrCodeLearner::TryLearn(PushButtonIrModule& module, std::optional<uint8_t> output) noexcept
{
    if (output && !module.HasIrCode(*output))
        return { .Status = IrCodeStatus::UnknownCode };

    const auto learnedOutput = output ? output : FindFreeOutput(module);
    if (!learnedOutput)
        return { .Status = IrCodeStatus::TooManyCodes };

    const auto& code = module.GetCapturedCode();
    if (!code)
    {
        module.StartLearning();
        return { .Status = IrCodeStatus::WaitingForCode };
    }

    if (const auto existing = module.FindIrCode(*code); existing && existing != learnedOutput)
        return { .Status = IrCodeStatus::AlreadyLearned, .Output = *existing };

    module.SetIrCode(*learnedOutput, code);
    return { .Status = IrCodeStatus::NoError, .Output = *learnedOutput };
}

void IrCodeLearner::Every100Ms() noexcept
{
    if (m_timeLeftIn100Ms > 0 && --m_timeLeftIn100Ms == 0)
        Stop();
}

void IrCodeLearner::Stop() noexcept
{
    const auto module = m_learningModule.lock();
    if (auto* irModule = PushButtonIrModule::TryCast(module.get()))
        irModule->StopLearning();

    m_learningModule.reset();
    m_timeLeftIn100Ms = 0;
}
