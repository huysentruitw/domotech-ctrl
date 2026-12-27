#pragma once

#include <Filter.h>

#include <memory>
#include <optional>
#include <string>
#include <string_view>

enum class CreateFilterStatus
{
    NoError = 0,

    InvalidName = 1,
    FailedToStoreFilter = 2,
    FailedToParseConnections = 3,
    UnknownFilterType = 4,
    InvalidSettings = 5,
    MembersNotSupported = 6,
    InvalidMember = 7,
    ScheduleNotSupported = 8,
    InvalidSchedule = 9,

    PinDirectionsMismatch = 10,
    UnknownRemoteModule = 11,
    LocalPinIndexOutOfRange = 12,
    RemotePinIndexOutOfRange = 13,
    PinConnectionFailed = 14,
};

struct CreateFilterResult
{
    CreateFilterStatus Status;
    std::optional<size_t> FailedAtMappingIndex = std::nullopt;
    std::string Id = {};
};

constexpr std::string_view DescribeCreateFilterStatus(CreateFilterStatus status) noexcept
{
    switch (status)
    {
        case CreateFilterStatus::NoError: return "No error";
        case CreateFilterStatus::InvalidName: return "Invalid name";
        case CreateFilterStatus::FailedToStoreFilter: return "Failed to store filter";
        case CreateFilterStatus::FailedToParseConnections: return "Failed to parse connections";
        case CreateFilterStatus::UnknownFilterType: return "Unknown filter type";
        case CreateFilterStatus::InvalidSettings: return "Invalid settings";
        case CreateFilterStatus::MembersNotSupported: return "This type of filter cannot have members";
        case CreateFilterStatus::InvalidMember: return "A member does not exist or cannot be in a group";
        case CreateFilterStatus::ScheduleNotSupported: return "This type of filter cannot have a schedule";
        case CreateFilterStatus::InvalidSchedule: return "Invalid schedule";
        case CreateFilterStatus::PinDirectionsMismatch: return "Pin directions mismatch";
        case CreateFilterStatus::UnknownRemoteModule: return "Unknown remote module";
        case CreateFilterStatus::LocalPinIndexOutOfRange: return "Local pin index out of range";
        case CreateFilterStatus::RemotePinIndexOutOfRange: return "Remote pin index out of range";
        case CreateFilterStatus::PinConnectionFailed: return "Pin connection failed";
    }

    return "Unknown error";
}
