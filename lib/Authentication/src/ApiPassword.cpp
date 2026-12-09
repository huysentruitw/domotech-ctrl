#include "ApiPassword.h"

#include <algorithm>

namespace
{
    constexpr std::string_view BearerScheme = "Bearer";

    bool IsBlank(char c) noexcept
    {
        return c == ' ' || c == '\t';
    }

    bool IsPrintableAscii(char c) noexcept
    {
        return c >= ' ' && c <= '~';
    }

    char ToLowerAscii(char c) noexcept
    {
        return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    }

    bool EqualsIgnoringCase(std::string_view left, std::string_view right) noexcept
    {
        return left.size() == right.size()
            && std::equal(left.begin(), left.end(), right.begin(), [](char l, char r) { return ToLowerAscii(l) == ToLowerAscii(r); });
    }

    std::string_view TrimBlanks(std::string_view text) noexcept
    {
        while (!text.empty() && IsBlank(text.front()))
            text.remove_prefix(1);

        while (!text.empty() && IsBlank(text.back()))
            text.remove_suffix(1);

        return text;
    }
}

ApiPassword::ApiPassword(const IPasswordHasher& hasher, IPasswordHashStore& store) noexcept
    : m_hasher(hasher)
    , m_store(store)
{
}

bool ApiPassword::IsSet() const noexcept
{
    return m_store.Load().has_value();
}

bool ApiPassword::Authorizes(std::string_view authorizationHeader) const noexcept
{
    const auto storedHash = m_store.Load();
    if (!storedHash)
        return true;

    const auto token = TryGetBearerToken(authorizationHeader);
    if (!token)
        return false;

    const auto tokenHash = m_hasher.Hash(*token);
    return tokenHash && EqualsInConstantTime(*tokenHash, *storedHash);
}

ChangePasswordStatus ApiPassword::Change(std::string_view newPassword) noexcept
{
    if (!IsValid(newPassword))
        return ChangePasswordStatus::InvalidPassword;

    const auto hash = m_hasher.Hash(newPassword);
    if (!hash)
        return ChangePasswordStatus::FailedToHashPassword;

    if (!m_store.Save(*hash))
        return ChangePasswordStatus::FailedToStorePassword;

    return ChangePasswordStatus::NoError;
}

bool ApiPassword::IsValid(std::string_view password) noexcept
{
    return !password.empty()
        && password.size() <= MaxLength
        && !IsBlank(password.front())
        && !IsBlank(password.back())
        && std::all_of(password.begin(), password.end(), IsPrintableAscii);
}

std::optional<std::string_view> ApiPassword::TryGetBearerToken(std::string_view authorizationHeader) noexcept
{
    const std::string_view header = TrimBlanks(authorizationHeader);
    if (header.size() <= BearerScheme.size()
        || !EqualsIgnoringCase(header.substr(0, BearerScheme.size()), BearerScheme)
        || !IsBlank(header[BearerScheme.size()]))
    {
        return std::nullopt;
    }

    return TrimBlanks(header.substr(BearerScheme.size()));
}

bool ApiPassword::EqualsInConstantTime(const PasswordHash& left, const PasswordHash& right) noexcept
{
    uint8_t difference = 0;
    for (size_t i = 0; i < left.size(); i++)
        difference |= left[i] ^ right[i];

    return difference == 0;
}
