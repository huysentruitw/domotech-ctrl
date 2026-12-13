#pragma once

#include <IPasswordHasher.h>

#include "psa/crypto.h"

class Sha256PasswordHasher final : public IPasswordHasher
{
public:
    std::optional<PasswordHash> Hash(std::string_view password) const noexcept override
    {
        PasswordHash hash;
        size_t length = 0;
        const psa_status_t status = psa_hash_compute(PSA_ALG_SHA_256,
            reinterpret_cast<const uint8_t*>(password.data()), password.size(),
            hash.data(), hash.size(), &length);

        if (status != PSA_SUCCESS || length != hash.size())
            return std::nullopt;

        return hash;
    }
};
