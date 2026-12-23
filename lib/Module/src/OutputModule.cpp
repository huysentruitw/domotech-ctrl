#include "OutputModule.h"

ProcessResponse OutputModule::Process() noexcept
{
    const auto response = Poll();

    // Only when the module answers, so an absent module costs no extra time on the bus
    if (response.Success)
        ResendUnconfirmedOutputs();

    return response;
}

void OutputModule::OnPinStateChanged(const Pin& pin) noexcept
{
    const int8_t index = FindIndex(pin, m_inputPins);
    if (index >= 0)
        m_inputPins[index]->SetConfirmed(SendOutput(index, pin));
}

void OutputModule::ResendUnconfirmedOutputs() noexcept
{
    for (uint8_t i = 0; i < m_inputPins.size(); ++i)
    {
        const auto& pin = m_inputPins[i];
        if (pin->IsConfirmed())
            continue;

        if (!SendOutput(i, *pin))
            return; // Try again after the next poll

        pin->SetConfirmed(true);
    }
}
