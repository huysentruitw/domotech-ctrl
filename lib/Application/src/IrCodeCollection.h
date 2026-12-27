#pragma once

#include <IIrCodeMatcher.h>
#include <IStorage.h>
#include <IrCode.h>

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

// The IR codes that were learned, shared by all modules with an IR receiver. A code keeps its number when others are removed.
class IrCodeCollection final : public IIrCodeMatcher
{
public:
    IrCodeCollection(IStorage& storage, std::string_view fileName) noexcept;

    bool LoadFromFile() noexcept;
    void Clear() noexcept;

    bool Contains(uint8_t number) const noexcept;
    std::optional<uint8_t> FindFreeNumber() const noexcept;

    std::optional<uint8_t> FindMatch(const IrCode& received) const noexcept override;
    bool CanMatch(const IrCode& start) const noexcept override;

    // Each of these saves the change. When that fails, or the number or name is not valid, nothing changes.
    bool Set(uint8_t number, const IrCode& code) noexcept; // Keeps the name when it replaces a code
    bool Rename(uint8_t number, std::string_view name) noexcept; // An empty name clears it
    bool Remove(uint8_t number) noexcept;

private:
    struct NamedCode
    {
        IrCode Code;
        std::string Name;
    };

    using Codes = std::map<uint8_t, NamedCode>;

    IStorage& m_storage;
    std::string m_fileName;
    Codes m_codes;

    bool Replace(Codes codes) noexcept;
};
