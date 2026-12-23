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
    if (index < 0)
        return;

    const uint16_t mask = 1 << index;
    if (SendOutput(index, pin))
        m_unconfirmedOutputs &= ~mask;
    else
        m_unconfirmedOutputs |= mask;
}

void OutputModule::ResendUnconfirmedOutputs() noexcept
{
    for (uint8_t i = 0; m_unconfirmedOutputs != 0 && i < m_inputPins.size(); ++i)
    {
        const uint16_t mask = 1 << i;
        if ((m_unconfirmedOutputs & mask) == 0)
            continue;

        if (!SendOutput(i, *m_inputPins[i]))
            return; // Try again after the next poll

        m_unconfirmedOutputs &= ~mask;
    }
}
