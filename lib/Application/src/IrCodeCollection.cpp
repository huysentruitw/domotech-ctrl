#include "IrCodeCollection.h"

#include "NumberUtilities.h"
#include "PinNames.h"

#include <IniReader.h>
#include <IniWriter.h>

#include <algorithm>
#include <utility>

namespace
{
    constexpr std::string_view Section = "IrCode";

    constexpr bool IsValidNumber(int number) noexcept
    {
        return number >= 1 && number <= IIrCodeMatcher::MaxCodes;
    }
}

IrCodeCollection::IrCodeCollection(IStorage& storage, std::string_view fileName) noexcept
    : m_storage(storage)
    , m_fileName(fileName)
{
}

bool IrCodeCollection::LoadFromFile() noexcept
{
    Codes codes;
    std::optional<int> number;
    std::optional<IrCode> code;
    std::string name;

    auto addCode = [&]()
    {
        if (number && IsValidNumber(*number) && code)
            codes.insert_or_assign((uint8_t)*number, NamedCode { .Code = *code, .Name = name });

        number.reset();
        code.reset();
        name.clear();
    };

    IniReader iniReader;
    iniReader.OnSection([&](std::string_view section) { addCode(); });
    iniReader.OnKeyValue([&](std::string_view section, std::string_view key, std::string_view value)
    {
        if (section != Section)
            return;

        if (key == "Number") number = NumberUtilities::ParseInt(value);
        else if (key == "Code") code = IrCode::TryParse(value);
        else if (key == "Name" && IsValidPinName(value)) name = value;
    });

    if (!m_storage.ReadFileInChunks(
        m_fileName,
        [&](const char* chunk, size_t chunkSize)
        {
            iniReader.Feed(chunk, chunkSize);
            return true;
        }))
    {
        return false;
    }

    iniReader.Finalize();
    addCode();

    m_codes = std::move(codes);
    return true;
}

void IrCodeCollection::Clear() noexcept
{
    m_storage.RemoveFile(m_fileName); // ignore result
    m_codes.clear();
}

bool IrCodeCollection::Contains(uint8_t number) const noexcept
{
    return m_codes.contains(number);
}

std::optional<uint8_t> IrCodeCollection::FindFreeNumber() const noexcept
{
    for (uint8_t number = 1; number <= MaxCodes; number++)
    {
        if (!Contains(number))
            return number;
    }

    return std::nullopt;
}

std::optional<uint8_t> IrCodeCollection::FindMatch(const IrCode& received) const noexcept
{
    for (const auto& [number, learned] : m_codes)
    {
        if (learned.Code.Matches(received))
            return number;
    }

    return std::nullopt;
}

bool IrCodeCollection::CanMatch(const IrCode& start) const noexcept
{
    return std::any_of(m_codes.begin(), m_codes.end(), [&](const auto& entry) { return entry.second.Code.StartsWith(start); });
}

bool IrCodeCollection::Set(uint8_t number, const IrCode& code) noexcept
{
    if (!IsValidNumber(number))
        return false;

    auto codes = m_codes;
    codes[number].Code = code;
    return Replace(std::move(codes));
}

bool IrCodeCollection::Rename(uint8_t number, std::string_view name) noexcept
{
    if (!Contains(number) || !IsValidPinName(name))
        return false;

    auto codes = m_codes;
    codes[number].Name = name;
    return Replace(std::move(codes));
}

bool IrCodeCollection::Remove(uint8_t number) noexcept
{
    auto codes = m_codes;
    return codes.erase(number) > 0 && Replace(std::move(codes));
}

bool IrCodeCollection::Replace(Codes codes) noexcept
{
    IniWriter iniWriter;
    for (const auto& [number, learned] : codes)
    {
        iniWriter.WriteSection(Section);
        iniWriter.WriteKeyValue("Number", std::to_string(number));
        if (!learned.Name.empty())
            iniWriter.WriteKeyValue("Name", learned.Name);
        iniWriter.WriteKeyValue("Code", learned.Code.Format());
    }

    if (!m_storage.WriteFile(m_fileName, iniWriter.GetContent()))
        return false;

    m_codes = std::move(codes);
    return true;
}
