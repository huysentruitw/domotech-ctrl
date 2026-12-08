#pragma once

#include "Manager.h"

class KnownFiltersWriter final
{
public:
    KnownFiltersWriter() = delete; // Prevent instantiation of static class

    static bool Write(ChunkSinkFn sendChunk) noexcept;
};
