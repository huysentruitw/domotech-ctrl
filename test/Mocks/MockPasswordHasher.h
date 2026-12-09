#pragma once

#include <IPasswordHasher.h>

class MockPasswordHasher final : public IPasswordHasher
{
public:
    bool FailHashing = false;

    std::optional<PasswordHash> Hash(std::string_view password) const noexcept override
    {
        if (FailHashing)
            return std::nullopt;

        PasswordHash hash = {};
        for (size_t i = 0; i < password.size(); i++)
            hash[i % hash.size()] = static_cast<uint8_t>(hash[i % hash.size()] * 31 + static_cast<uint8_t>(password[i]) + 1);

        return hash;
    }
};
