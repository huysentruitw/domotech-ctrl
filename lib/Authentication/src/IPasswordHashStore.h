#pragma once

#include "PasswordHash.h"

#include <optional>

class IPasswordHashStore
{
public:
    virtual ~IPasswordHashStore() = default;

    virtual std::optional<PasswordHash> Load() const noexcept = 0;
    virtual bool Save(const PasswordHash& hash) noexcept = 0;
};
