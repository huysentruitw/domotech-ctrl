#pragma once

#include <IPasswordHashStore.h>

class MockPasswordHashStore final : public IPasswordHashStore
{
public:
    std::optional<PasswordHash> StoredHash;
    bool FailSaves = false;

    std::optional<PasswordHash> Load() const noexcept override
    {
        return StoredHash;
    }

    bool Save(const PasswordHash& hash) noexcept override
    {
        if (FailSaves)
            return false;

        StoredHash = hash;
        return true;
    }
};
