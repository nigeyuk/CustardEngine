// --- Custard Engine header v1 ---
// File: Engine/Programs/HostTopology.cpp
// Author: Nigel
// Created: 2026-12-31
// Modified: 2027-01-01
// Copyright: © 2026 Coding Custard Studios
// SHA-256: 63040bd0e9686a7a446bb9cf6e92db840ec61e24ac24c8001c4948da1da7b364
// --- End Custard Engine header ---

// Run HostTopology.exe to check Platform independently of
// engine startup. It sends a truncated record to the core counter, then
// queries Windows through Platform. A failed check sets a nonzero exit code.
#include "Platform/HostInfo.h"
#include "Platform/TopologyRecords.h"

#include <array>
#include <iostream>

int main() {
    // A Windows core record starts with its relationship (0) and byte size.
    // This synthetic header claims 48 bytes, but the buffer ends after eight.
    const std::array<std::uint32_t, 2> truncated{0, 48};
    if (custard::platform::detail::countPhysicalCores(std::as_bytes(std::span{truncated}))) {
        std::cerr << "Synthetic truncated record produced a core count\n";
        return 1;
    }
    std::cout << "Synthetic truncated record rejected\n";

    auto result = custard::platform::queryHostInfo();
    if (auto* error = std::get_if<custard::platform::HostError>(&result)) {
        std::cerr << error->operation << " failed";
        if (error->nativeCode) {
            std::cerr << " (Windows error " << *error->nativeCode << ')';
        }
        std::cerr << '\n';
        return 1;
    }
    const auto& host = std::get<custard::platform::HostInfo>(result);
    std::cout << "Native architecture: " << host.nativeArchitecture
              << "\nProcess pointer bits: " << host.processPointerBits
              << "\nTotal physical memory (bytes): " << host.totalPhysicalBytes
              << "\nPhysical cores: " << host.physicalCores
              << "\nActive logical processors: " << host.logicalProcessors << '\n';
    if (host.processPointerBits != 64 || host.totalPhysicalBytes == 0 ||
        host.physicalCores == 0 || host.logicalProcessors < host.physicalCores) {
        std::cerr << "Snapshot failed the x64 memory or processor count checks\n";
        return 1;
    }
    return 0;
}
