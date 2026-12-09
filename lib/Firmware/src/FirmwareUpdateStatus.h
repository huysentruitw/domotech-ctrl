#pragma once

enum class FirmwareUpdateStatus
{
    NoError = 0,

    EmptyImage = 1,
    ImageTooLarge = 2,
    NotAnAppImage = 3,
    SizeMismatch = 4,
    InvalidImage = 5,
    NoUpdatePartition = 6,
    FailedToBegin = 7,
    FailedToWrite = 8,
    FailedToActivate = 9,
};
