#pragma once

#include <IPinObserver.h>

#include "Filter.h"

#include <memory>
#include <vector>

class DigitalPassthroughFilter final : public Filter, private IPinObserver
{
public:
    DigitalPassthroughFilter(std::string_view id = {}) noexcept;

    std::weak_ptr<Pin> GetInputPin() const noexcept { return InputPin(); }
    std::weak_ptr<Pin> GetOutputPin() const noexcept { return OutputPin(); }

private:
    void Every100Ms() noexcept override { SendOutputsOnceAfterStart(); }

    const std::shared_ptr<Pin>& InputPin() const noexcept { return m_inputPins[0]; }
    const std::shared_ptr<Pin>& OutputPin() const noexcept { return m_outputPins[0]; }

    void OnPinStateChanged(const Pin& pin) noexcept override;
};
