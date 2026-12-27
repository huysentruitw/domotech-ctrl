#pragma once

enum class UpdateModuleStatus
{
    NoError = 0,

    UnknownModule = 1,
    PinIndexOutOfRange = 2,
    InvalidPinName = 3,
    FailedToStoreModules = 4,
    InvalidModuleName = 5,
    InvalidSettings = 6,
    NoIrReceiver = 7,
    InvalidIrCode = 8,
    DuplicateIrCode = 9,
};
