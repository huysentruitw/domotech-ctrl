#include "FilterConnections.h"

#include "ConnectionsParser.h"

#include <algorithm>
#include <utility>

namespace
{
    bool Contains(const PinConnections& connections, const PinConnection& connection) noexcept
    {
        return std::find(connections.begin(), connections.end(), connection) != connections.end();
    }
}

std::optional<PinConnections> TryResolveConnections(const Filter& filter, const ModuleCollection& modules, std::string_view text, CreateFilterResult& result) noexcept
{
    const auto fail = [&](CreateFilterStatus status, std::optional<size_t> failedAtMappingIndex = std::nullopt) -> std::optional<PinConnections>
    {
        result.Status = status;
        result.FailedAtMappingIndex = failedAtMappingIndex;
        return std::nullopt;
    };

    const auto mappings = TryParseConnections<MaxConnectionsPerFilter>(text);
    if (!mappings)
        return fail(CreateFilterStatus::FailedToParseConnections);

    PinConnections connections;
    connections.reserve(mappings->Count());

    for (size_t i = 0; i < mappings->Count(); i++)
    {
        const auto& mapping = (*mappings)[i];

        if (mapping.LocalPin.Direction == mapping.RemotePin.Direction)
            return fail(CreateFilterStatus::PinDirectionsMismatch, i);

        const auto module = modules.TryGetModuleByAddress(mapping.RemoteModule.Address);
        if (!module)
            return fail(CreateFilterStatus::UnknownRemoteModule, i);

        PinConnection connection
        {
            .Direction = mapping.LocalPin.Direction,
            .FilterPin = filter.GetPin(mapping.LocalPin.Direction, mapping.LocalPin.Index).lock(),
            .ModulePin = module->GetPin(mapping.RemotePin.Direction, mapping.RemotePin.Index).lock(),
        };

        if (!connection.FilterPin)
            return fail(CreateFilterStatus::LocalPinIndexOutOfRange, i);

        if (!connection.ModulePin)
            return fail(CreateFilterStatus::RemotePinIndexOutOfRange, i);

        const bool sameValueType = connection.FilterPin->GetState().index() == connection.ModulePin->GetState().index();
        if (!sameValueType || Contains(connections, connection))
            return fail(CreateFilterStatus::PinConnectionFailed, i);

        connections.push_back(std::move(connection));
    }

    result.Status = CreateFilterStatus::NoError;
    return connections;
}

PinConnections FindConnections(const Filter& filter, const ModuleCollection& modules) noexcept
{
    PinConnections connections;

    for (const auto direction : { PinDirection::Input, PinDirection::Output })
    {
        const auto moduleDirection = direction == PinDirection::Input ? PinDirection::Output : PinDirection::Input;
        for (size_t i = 0; i < filter.GetPinCount(direction); i++)
        {
            const auto filterPin = filter.GetPin(direction, i).lock();
            const auto connectedPins = filterPin->GetConnectedPins();

            for (const auto& module : modules)
            {
                for (size_t j = 0; j < module->GetPinCount(moduleDirection); j++)
                {
                    const auto modulePin = module->GetPin(moduleDirection, j).lock();
                    const bool isConnected = std::any_of(connectedPins.begin(), connectedPins.end(),
                        [&](const std::weak_ptr<Pin>& pin) { return pin.lock() == modulePin; });
                    if (modulePin && isConnected)
                        connections.push_back({ .Direction = direction, .FilterPin = filterPin, .ModulePin = modulePin });
                }
            }
        }
    }

    return connections;
}

void ChangeConnections(Filter& filter, const PinConnections& current, const PinConnections& wanted) noexcept
{
    const auto connectNew = [&](PinDirection direction)
    {
        for (const auto& connection : wanted)
        {
            if (connection.Direction == direction && !Contains(current, connection))
                Pin::Connect(connection.InputPin(), connection.OutputPin());
        }
    };

    const auto disconnectOld = [&](PinDirection direction)
    {
        for (const auto& connection : current)
        {
            if (connection.Direction == direction && !Contains(wanted, connection))
                Pin::Disconnect(connection.InputPin(), connection.OutputPin());
        }
    };

    const bool outputsChange = std::any_of(current.begin(), current.end(),
        [&](const PinConnection& connection) { return connection.Direction == PinDirection::Output && !Contains(wanted, connection); });
    if (outputsChange)
        filter.OnOutputsDisconnecting();

    // Never without feedback in between: the filter would switch off
    connectNew(PinDirection::Input);
    disconnectOld(PinDirection::Input);

    // Never on the old and the new output at once
    disconnectOld(PinDirection::Output);
    connectNew(PinDirection::Output);
}
