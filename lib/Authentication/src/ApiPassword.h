#pragma once

#include "ChangePasswordStatus.h"
#include "IPasswordHasher.h"
#include "IPasswordHashStore.h"

#include <cstddef>
#include <optional>
#include <string_view>

class ApiPassword final
{
public:
    static constexpr size_t MaxLength = 64;

    ApiPassword(const IPasswordHasher& hasher, IPasswordHashStore& store) noexcept;

    bool IsSet() const noexcept;
    bool Authorizes(std::string_view authorizationHeader) const noexcept;
    ChangePasswordStatus Change(std::string_view newPassword) noexcept;

    static bool IsValid(std::string_view password) noexcept;

private:
    const IPasswordHasher& m_hasher;
    IPasswordHashStore& m_store;

    static std::optional<std::string_view> TryGetBearerToken(std::string_view authorizationHeader) noexcept;
    static bool EqualsInConstantTime(const PasswordHash& left, const PasswordHash& right) noexcept;
};
