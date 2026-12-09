#pragma once

#include <IFilterStateStore.h>
#include <IniReader.h>

#include <map>
#include <string>
#include <vector>

class MockFilterStateStore final : public IFilterStateStore
{
public:
    std::map<std::string, std::string, std::less<>> States;
    int Saves = 0;

    bool LoadState(std::string_view filterId, FunctionRef<void(std::string_view key, std::string_view value)> onValue) noexcept override
    {
        const auto it = States.find(filterId);
        if (it == States.end())
            return false;

        std::vector<std::pair<std::string, std::string>> values;
        IniReader iniReader;
        iniReader.OnKeyValue([&](std::string_view, std::string_view key, std::string_view value) { values.emplace_back(key, value); });
        iniReader.Feed(it->second.data(), it->second.size());
        iniReader.Finalize();

        for (const auto& [key, value] : values)
            onValue(key, value);

        return true;
    }

    bool SaveState(std::string_view filterId, FunctionRef<void(IniWriter& iniWriter)> writeState) noexcept override
    {
        IniWriter iniWriter;
        iniWriter.WriteSection("State");
        writeState(iniWriter);
        States.insert_or_assign(std::string(filterId), iniWriter.GetContent());
        Saves++;
        return true;
    }
};
