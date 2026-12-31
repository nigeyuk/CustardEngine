// --- Custard Engine header v1 ---
// File: Engine/Source/Platform/HostInfo.cpp
// Author: Nigel
// Created: 2026-12-31
// Modified: 2026-12-31
// Copyright: © 2026 Coding Custard Studios
// SHA-256: d817fc89c9447b0267e0d3af760edafaa4e2d4022f85f4075c7cfea874ee58a0
// --- End Custard Engine header ---

// The host diagnostic enters Platform through queryHostInfo. This file owns
// the Windows calls and their temporary storage. Only a finished snapshot
// or an error leaves the query, including when a topology record is invalid.
#include "HostInfo.h"
#include "TopologyRecords.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <climits>
#include <cstring>
#include <memory>
#include <new>

namespace custard::platform {
namespace {
using Record = SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX;

std::variant<std::uint32_t, HostError> readPhysicalCores() {
    constexpr auto operation = "GetLogicalProcessorInformationEx";
    DWORD bytes = 0;
    if (GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &bytes)) {
        return HostError{"Measure core records: unexpected empty result", {}};
    }
    DWORD error = GetLastError();
    if (error != ERROR_INSUFFICIENT_BUFFER) {
        return HostError{operation, error};
    }
    // Hardware can change between calls. Retry only if Windows supplies a
    // larger requirement. The buffer is released on every return or retry.
    while (bytes > 0) {
        const DWORD capacity = bytes;
        std::unique_ptr<std::byte[]> buffer(new (std::nothrow) std::byte[capacity]);
        if (!buffer) {
            return HostError{"Allocate core record buffer", {}};
        }
        if (GetLogicalProcessorInformationEx(RelationProcessorCore,
                reinterpret_cast<Record*>(buffer.get()), &bytes)) {
            if (bytes <= capacity) {
                if (auto cores = detail::countPhysicalCores({buffer.get(), bytes})) {
                    return *cores;
                }
            }
            return HostError{"Validate returned core records", {}};
        }
        error = GetLastError();
        if (error != ERROR_INSUFFICIENT_BUFFER || bytes <= capacity) {
            return HostError{operation, error};
        }
    }
    return HostError{"Measure core records: zero buffer size", {}};
}
}

std::optional<std::uint32_t> detail::countPhysicalCores(std::span<const std::byte> records) {
    constexpr auto masksOffset = offsetof(Record, Processor) + offsetof(PROCESSOR_RELATIONSHIP, GroupMask);
    constexpr auto countOffset = offsetof(Record, Processor) + offsetof(PROCESSOR_RELATIONSHIP, GroupCount);
    std::uint32_t cores = 0;
    if (records.empty()) {
        return {};
    }
    while (!records.empty()) {
        // Copy individual fields after checking their bounds. A malformed
        // record size could leave the next record at an unaligned address.
        if (records.size() < offsetof(Record, Processor)) {
            return {};
        }
        DWORD size;
        DWORD relationship;
        static_assert(sizeof(relationship) == sizeof(Record::Relationship));
        std::memcpy(&size, records.data() + offsetof(Record, Size), sizeof(size));
        std::memcpy(&relationship, records.data() + offsetof(Record, Relationship), sizeof(relationship));
        if (relationship != RelationProcessorCore || size < masksOffset || size > records.size()) {
            return {};
        }
        WORD groups;
        std::memcpy(&groups, records.data() + countOffset, sizeof(groups));
        if (groups == 0 || groups > (size - masksOffset) / sizeof(GROUP_AFFINITY)) {
            return {};
        }
        ++cores;
        records = records.subspan(size);
    }
    return cores;
}

std::variant<HostInfo, HostError> queryHostInfo() {
    SYSTEM_INFO system{};
    GetNativeSystemInfo(&system);
    std::string_view architecture;
    // Windows can report x64 to an emulated x64 executable on ARM64.
    // The process machine is UNKNOWN when this executable runs natively.
    USHORT processMachine, nativeMachine;
    if (!IsWow64Process2(GetCurrentProcess(), &processMachine, &nativeMachine)) {
        return HostError{"IsWow64Process2", GetLastError()};
    }
    if (processMachine != IMAGE_FILE_MACHINE_UNKNOWN && nativeMachine == IMAGE_FILE_MACHINE_ARM64) {
        architecture = "ARM64";
    } else {
        switch (system.wProcessorArchitecture) {
        case PROCESSOR_ARCHITECTURE_AMD64: architecture = "x64"; break;
        case PROCESSOR_ARCHITECTURE_ARM64: architecture = "ARM64"; break;
        default: return HostError{"Identify native host architecture", {}};
        }
    }

    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    if (!GlobalMemoryStatusEx(&memory)) {
        return HostError{"GlobalMemoryStatusEx", GetLastError()};
    }
    if (memory.ullTotalPhys == 0) {
        return HostError{"Validate total physical memory", {}};
    }
    auto cores = readPhysicalCores();
    if (auto* error = std::get_if<HostError>(&cores)) {
        return *error;
    }
    const DWORD logical = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    if (logical == 0) {
        return HostError{"GetActiveProcessorCount", GetLastError()};
    }
    return HostInfo{architecture, sizeof(void*) * CHAR_BIT, memory.ullTotalPhys,
                    std::get<std::uint32_t>(cores), logical};
}
}
