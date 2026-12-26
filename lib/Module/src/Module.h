#pragma once

#include <Bus.h>
#include <IniWriter.h>
#include <Node.h>

#include "ModuleType.h"

#include <cstdint>
#include <string>
#include <string_view>

struct ProcessResponse
{
    bool Success;
    bool BoostPriority = false;
};

class Module : public Node
{
public:
    Module(const Bus& bus, const uint8_t address, const ModuleType moduleType) noexcept;

    virtual uint16_t GenerateInitialData() const noexcept = 0;

    void Tick(uint16_t tick) noexcept;
    virtual ProcessResponse Process() noexcept = 0;

    uint8_t GetAddress() const noexcept;
    ModuleType GetType() const noexcept;

    // Given by the user; empty when the module has no name
    std::string_view GetName() const noexcept;
    void SetName(std::string_view name) noexcept;

    // False once so many polls in a row failed that the module is polled at the lowest rate
    bool IsAnswering() const noexcept;

    void WriteDescriptor(IniWriter& iniWriter) const noexcept;

protected:
    ScanResponse Exchange(const uint16_t data, const bool forceDataExchange) const noexcept;

    // Sends the state of an input pin to the module. When the module does not confirm it, Tick sends it again after
    // the next successful poll, with the state the pin has by then. Switching on waits while an output still has to be
    // switched off: the two can be the directions of one motor.
    void UpdateOutput(const Pin& pin) noexcept;

    // Returns whether the module confirmed the command; for modules with outputs to override
    virtual bool SendOutput(uint8_t index, const Pin& pin) const noexcept { return true; }

    // Called when the module stops answering; for modules with values that must not be trusted from then on
    virtual void OnStoppedAnswering() noexcept {}

private:
    const Bus& m_bus;
    const uint8_t m_address;
    const ModuleType m_type;
    std::string m_name;

    static constexpr uint8_t LowestPriority = 128; // Polled once every this many ticks
    const uint8_t m_defaultPriority;
    uint8_t m_priority;

    uint16_t m_unconfirmedOutputs = 0; // One bit per input pin; no module has more than 16

    // The outputs keep their state while the controller restarts, so after a start they are all sent once. That waits for
    // the second answer: by then every module was polled, so an output that must stay on is not switched off in between
    bool m_hasAnswered = false;

    void SendUnconfirmedOutputs() noexcept;
    void MarkConnectedOutputsUnconfirmed() noexcept;
    bool IsWaitingForOff() const noexcept;
};
