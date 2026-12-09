#pragma once

#include "CreateFilterResult.h"

enum class UpdateFilterStatus
{
    NoError = 0,

    UnknownFilter = 1,
    InvalidReplacement = 2,
    FailedToStoreFilter = 3,
    TypeMismatch = 4,
};

struct UpdateFilterResult
{
    UpdateFilterStatus Status;
    CreateFilterResult Replacement = { .Status = CreateFilterStatus::NoError };
};
