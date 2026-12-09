#pragma once

enum class ChangePasswordStatus
{
    NoError = 0,

    InvalidPassword = 1,
    FailedToHashPassword = 2,
    FailedToStorePassword = 3,
};
