#pragma once

#include <IPinObserver.h>

#include "Module.h"

#include <cstdint>

// A module whose input pins drive its outputs (relays, dimmer channels, LEDs).
// A command that gets lost on the bus is sent again after the next successful poll, with the state the pin has by then.
class OutputModule : public Module, protected IPinObserver
{
public:
    ProcessResponse Process() noexcept final;

protected:
    using Module::Module;

    virtual ProcessResponse Poll() noexcept = 0;

    // Sends the state of an input pin to the module; returns false when the module did not confirm it
    virtual bool SendOutput(uint8_t index, const Pin& pin) const noexcept = 0;

private:
    uint16_t m_unconfirmedOutputs = 0; // One bit per input pin; no module has more than 16

    void OnPinStateChanged(const Pin& pin) noexcept override;
    void ResendUnconfirmedOutputs() noexcept;
};
