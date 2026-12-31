// --- Custard Engine header v1 ---
// File: Engine/Source/Platform/TopologyRecords.h
// Author: Nigel
// Created: 2026-12-31
// Modified: 2026-12-31
// Copyright: © 2026 Coding Custard Studios
// SHA-256: e02ff7d96783f85ed82ed8030fccd6adca4d5ec0ae54a5fc663fc06b0898b1ef
// --- End Custard Engine header ---

// Private to the Windows query and its standalone diagnostic. Sharing the
// byte parser lets the diagnostic exercise the production bounds checks
// without changing machine state or exposing Windows types to callers.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace custard::platform::detail {
// Borrows exactly the returned bytes for this call. Returns the number of
// complete core records, or no value for empty or malformed input. No writes.
std::optional<std::uint32_t> countPhysicalCores(std::span<const std::byte> records);
}
