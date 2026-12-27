#pragma once

#include <cstdint>

enum class RemoteKeyStatus
{
    NoError = 0,

    WaitingForKey = 1,
    UnknownModule = 2,
    NoIrReceiver = 3,
    OutputOutOfRange = 4,
    TooManyKeys = 5,
    AlreadyLearned = 6,
    StillConnected = 7,
    FailedToStoreModules = 8,
};

struct RemoteKeyResult
{
    RemoteKeyStatus Status;
    uint8_t Output = 0; // Of the key, when it is learned
};
