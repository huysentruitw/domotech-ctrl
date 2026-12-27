#pragma once

#include <cstdint>

enum class IrCodeStatus
{
    NoError = 0,

    WaitingForCode = 1,
    UnknownModule = 2,
    NoIrReceiver = 3,
    UnknownCode = 4,
    TooManyCodes = 5,
    AlreadyLearned = 6,
    StillConnected = 7,
    InvalidName = 8,
    FailedToStoreCodes = 9,
};

struct IrCodeResult
{
    IrCodeStatus Status;
    uint8_t Number = 0; // Of the code, when it is learned
};
