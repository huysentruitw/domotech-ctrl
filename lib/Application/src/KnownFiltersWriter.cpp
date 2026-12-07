#include "KnownFiltersWriter.h"

#include <FilterFactory.h>
#include <IniWriter.h>

bool KnownFiltersWriter::Write(ChunkSinkFn sendChunk) noexcept
{
    bool first = true;
    for (const auto type : FilterFactory::KnownFilterTypes)
    {
        const auto filter = FilterFactory::TryCreateFilter(type, {});
        if (!filter)
            continue;

        IniWriter iniWriter;
        filter->WriteDescriptor(iniWriter);

        if ((!first && !sendChunk("\n")) || !sendChunk(iniWriter.GetContent()))
            return false;

        first = false;
    }

    return true;
}
