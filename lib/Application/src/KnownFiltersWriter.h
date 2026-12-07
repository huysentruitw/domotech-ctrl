#pragma once

#include <FunctionRef.h>

#include <string_view>

using ChunkSinkFn = FunctionRef<bool(std::string_view chunk)>;

class KnownFiltersWriter final
{
public:
    KnownFiltersWriter() = delete; // Prevent instantiation of static class

    static bool Write(ChunkSinkFn sendChunk) noexcept;
};
