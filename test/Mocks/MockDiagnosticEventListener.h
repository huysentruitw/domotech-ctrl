#pragma once

#include <IDiagnosticEventListener.h>

#include <cstdint>
#include <utility>
#include <vector>

class MockDiagnosticEventListener final : public IDiagnosticEventListener
{
public:
    void OnAnswered(uint8_t address, uint8_t retries) noexcept override { Answered.emplace_back(address, retries); }
    void OnNotAnswered(uint8_t address) noexcept override { NotAnswered.push_back(address); }

    std::vector<std::pair<uint8_t /*address*/, uint8_t /*retries*/>> Answered;
    std::vector<uint8_t /*address*/> NotAnswered;
};
