#pragma once

#include "KeyVault.h"

#include <IPasswordHashStore.h>

class KeyVaultPasswordHashStore final : public IPasswordHashStore
{
public:
    std::optional<PasswordHash> Load() const noexcept override
    {
        return KeyVault::LoadApiPasswordHash();
    }

    bool Save(const PasswordHash& hash) noexcept override
    {
        return KeyVault::SaveApiPasswordHash(hash);
    }
};
