#pragma once

#include "PasswordHash.h"

#include <optional>
#include <string_view>

class IPasswordHasher
{
public:
    virtual ~IPasswordHasher() = default;

    virtual std::optional<PasswordHash> Hash(std::string_view password) const noexcept = 0;
};
