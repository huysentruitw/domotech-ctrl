#include "Module.h"

#include <utility>

Module::Module(const Bus& bus, const uint8_t address, const ModuleType type, const uint8_t defaultPriority) noexcept
    : m_bus(bus)
    , m_address(address)
    , m_type(type)
    , m_defaultPriority(defaultPriority)
{
    char id[8];
    int len = snprintf(id, sizeof(id), "A%u", m_address);
    SetId(std::string_view(id, len));
    m_priority = m_defaultPriority;
}

void Module::Tick(uint16_t tick) noexcept
{
    if ((tick + m_address) % m_priority != 0)
        return;

    m_scanCounters.Scans++;
    auto response = Process();

    if (response.Success)
    {
        m_priority = response.BoostPriority ? 1 : m_defaultPriority;

        // The outputs kept their state while the controller restarted, so send what they have to be now. Filters with
        // feedback just got it from this first poll, and so keep on what is on
        if (!m_hasAnswered)
        {
            m_hasAnswered = true;
            MarkConnectedOutputsUnconfirmed();
        }

        ResendUnconfirmedOutputs();
    }
    else
    {
        const bool wasAnswering = IsAnswering();
        m_priority = (uint8_t)std::min<uint16_t>(m_priority << 1, LowestPriority);

        if (wasAnswering && !IsAnswering())
            OnStoppedAnswering();
    }
}

ScanResponse Module::Exchange(const uint16_t data, const bool forceDataExchange) const noexcept
{
    const auto response = m_bus.Exchange(m_address, data, forceDataExchange);

    if (response.Success)
        m_scanCounters.Retries += response.Retries;
    else if (IsAnswering())
        m_scanCounters.Failures++;

    return response;
}

void Module::UpdateOutput(const Pin& pin) noexcept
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

void Module::MarkConnectedOutputsUnconfirmed() noexcept
{
    // Only connected ones: an output that no filter uses is not ours to switch
    for (uint8_t i = 0; i < m_inputPins.size(); ++i)
    {
        if (m_inputPins[i]->IsConnected())
            m_unconfirmedOutputs |= 1 << i;
    }
}

void Module::ResendUnconfirmedOutputs() noexcept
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

uint8_t Module::GetAddress() const noexcept
{
    return m_address;
}

ModuleType Module::GetType() const noexcept
{
    return m_type;
}

std::string_view Module::GetName() const noexcept
{
    return m_name;
}

void Module::SetName(std::string_view name) noexcept
{
    m_name = name;
}

bool Module::IsAnswering() const noexcept
{
    return m_priority < LowestPriority;
}

ScanCounters Module::TakeScanCounters() noexcept
{
    return std::exchange(m_scanCounters, {});
}

void Module::WriteDescriptor(IniWriter& iniWriter) const noexcept
{
    iniWriter.WriteSection("Module");
    iniWriter.WriteKeyValue("Id", GetId());
    iniWriter.WriteKeyValue("Type", GetModuleTypeName(GetType()));
    iniWriter.WriteKeyValue("Address", std::to_string(GetAddress()));
    iniWriter.WriteKeyValue("Name", GetName());

    char key[16];
    char value[64];

    for (std::size_t i = 0; i < m_inputPins.size(); ++i)
    {
        if (const auto& sharedPin = m_inputPins[i])
        {
            const auto keyLen = snprintf(key, sizeof(key), "Input.%zu", i);
            const auto pinName = sharedPin->GetName();
            const auto valueLen = snprintf(value, sizeof(value), "%.*s,%s", (int)pinName.length(), pinName.data(), PinStateTypes[sharedPin->GetState().index()]);
            iniWriter.WriteKeyValue(std::string_view(key, keyLen), std::string_view(value, valueLen));
        }
    }

    for (std::size_t i = 0; i < m_outputPins.size(); ++i)
    {
        if (const auto& sharedPin = m_outputPins[i])
        {
            const auto keyLen = snprintf(key, sizeof(key), "Output.%zu", i);
            const auto pinName = sharedPin->GetName();
            const auto valueLen = snprintf(value, sizeof(value), "%.*s,%s", (int)pinName.length(), pinName.data(), PinStateTypes[sharedPin->GetState().index()]);
            iniWriter.WriteKeyValue(std::string_view(key, keyLen), std::string_view(value, valueLen));
        }
    }

    for (const auto& setting : GetSettingDescriptors())
        iniWriter.WriteKeyValue(std::string("Setting.").append(setting.Name), setting.Describe());

    if (const auto settings = FormatSettings(); !settings.empty())
        iniWriter.WriteKeyValue("Settings", settings);

    WriteStoredData(iniWriter);
}
