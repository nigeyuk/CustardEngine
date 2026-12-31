// --- Custard Engine header v1 ---
// File: Engine/Source/Platform/LogOutput.h
// Author: Nigel
// Created: 2026-12-31
// Modified: 2026-12-31
// Copyright: © 2026 Coding Custard Studios
// SHA-256: 49f4aebae072abca3cc01e4323c5e15fb3a88070def9b77532a4aa536232c406
// --- End Custard Engine header ---

// Core's standalone logger calls this Windows output boundary to open a
// new file and write batches. The diagnostic and emergency path use the
// same independent console function. Platform never calls the logger.
#pragma once

#include <filesystem>
#include <string_view>
#include <system_error>

namespace custard::platform {
class LogFile {
public:
    // Starts closed. Destruction releases a file still owned by this object.
    LogFile() = default;
    ~LogFile();
    LogFile(const LogFile&) = delete;
    LogFile& operator=(const LogFile&) = delete;

    // Opens a new file exclusively at path. Returns the native error on
    // failure. On success this object owns the file until close or destruction.
    std::error_code open(const std::filesystem::path& path) noexcept;
    // Writes one complete batch to the open file or returns an error.
    std::error_code write(std::string_view bytes) noexcept;
    // Releases the handle if open and returns any native close error.
    std::error_code close() noexcept;

private:
    void* handle_ = nullptr; // Owned Windows handle, set only by successful open.
};

// Makes one direct write to stdout or stderr. Uses caller-owned bytes only
// during the call. Returns false on any error or short write.
bool writeConsole(bool errorStream, std::string_view text) noexcept;

// Returns the Windows identifier of the calling producer thread.
unsigned long logThreadId() noexcept;
}
