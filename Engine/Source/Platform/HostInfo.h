// --- Custard Engine header v1 ---
// File: Engine/Source/Platform/HostInfo.h
// Author: Nigel
// Created: 2026-12-31
// Modified: 2026-12-31
// Copyright: © 2026 Coding Custard Studios
// SHA-256: 577421e78bf72a782f5e156d9586ebcddf516174513d13b42c7d075214195a0e
// --- End Custard Engine header ---

// The standalone diagnostic calls this read-only Platform query before any
// engine startup exists. All returned values survive the query's temporary
// Windows buffers. The caller chooses how to display the result.
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>
#include <variant>

namespace custard::platform {
struct HostInfo {
    // Each successful query fills these fields once in the caller's snapshot.
    std::string_view nativeArchitecture; // Static architecture name for the host CPU.
    std::uint32_t processPointerBits;    // Width of a pointer in the calling executable.
    std::uint64_t totalPhysicalBytes;    // Physical RAM visible to Windows at query time.
    std::uint32_t physicalCores;         // One per core record returned across packages.
    std::uint32_t logicalProcessors;     // Active processors across all processor groups.
};

struct HostError {
    std::string_view operation; // Static description of the step that failed.
    std::optional<std::uint32_t> nativeCode; // Saved Windows error, absent for local checks.
};

// Reads the current host without arguments or external side effects. Returns
// either a complete snapshot or the first failed operation and its error.
std::variant<HostInfo, HostError> queryHostInfo();
}
