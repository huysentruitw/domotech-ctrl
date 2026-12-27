#pragma once

#include <IIrCodeMatcher.h>

#include <map>
#include <string_view>

class MockIrCodeMatcher final : public IIrCodeMatcher
{
public:
    void Add(uint8_t number, std::string_view code) noexcept
    {
        m_codes[number] = *IrCode::TryParse(code);
    }

    std::optional<uint8_t> FindMatch(const IrCode& received) const noexcept override
    {
        for (const auto& [number, code] : m_codes)
        {
            if (code.Matches(received))
                return number;
        }

        return std::nullopt;
    }

    bool CanMatch(const IrCode& start) const noexcept override
    {
        for (const auto& [number, code] : m_codes)
        {
            if (code.StartsWith(start))
                return true;
        }

        return false;
    }

private:
    std::map<uint8_t, IrCode> m_codes;
};
