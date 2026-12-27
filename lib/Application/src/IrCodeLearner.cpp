#include "IrCodeLearner.h"

IrCodeLearner::IrCodeLearner(IrCodeCollection& codes) noexcept
    : m_codes(codes)
{
}

IrCodeResult IrCodeLearner::Learn(const std::shared_ptr<Module>& module, std::optional<uint8_t> number) noexcept
{
    if (m_learningModule.lock() != module)
        Stop();

    auto* irModule = PushButtonIrModule::TryCast(module.get());
    if (!irModule)
        return { .Status = IrCodeStatus::NoIrReceiver };

    m_learningModule = module;
    const auto result = TryLearn(*irModule, number);
    if (result.Status == IrCodeStatus::WaitingForCode)
        m_timeLeftIn100Ms = LearningTimeIn100Ms;
    else
        Stop();

    return result;
}

IrCodeResult IrCodeLearner::TryLearn(PushButtonIrModule& module, std::optional<uint8_t> number) noexcept
{
    if (number && !m_codes.Contains(*number))
        return { .Status = IrCodeStatus::UnknownCode };

    const auto learnedNumber = number ? number : m_codes.FindFreeNumber();
    if (!learnedNumber)
        return { .Status = IrCodeStatus::TooManyCodes };

    const auto& code = module.GetCapturedCode();
    if (!code)
    {
        module.StartLearning();
        return { .Status = IrCodeStatus::WaitingForCode };
    }

    if (const auto existing = m_codes.FindMatch(*code); existing && existing != learnedNumber)
        return { .Status = IrCodeStatus::AlreadyLearned, .Number = *existing };

    if (!m_codes.Set(*learnedNumber, *code))
        return { .Status = IrCodeStatus::FailedToStoreCodes };

    return { .Status = IrCodeStatus::NoError, .Number = *learnedNumber };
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
