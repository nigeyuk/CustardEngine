// --- Custard Engine header v1 ---
// File: Engine/Source/Platform/LogOutput.cpp
// Author: Nigel
// Created: 2026-12-31
// Modified: 2026-12-31
// Copyright: © 2026 Coding Custard Studios
// SHA-256: ea677aac15c9f7eea2025bd153f6c5174d53e1881977306af04fe8e713d117ba
// --- End Custard Engine header ---

// Implements the Windows file and standard stream operations used by Core
// and LogDiagnostic. Capture native errors before releasing handles. There
// is no dependency on the logging queue or the window subsystem.
#include "LogOutput.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <limits>
#include <utility>

namespace custard::platform {
namespace {
std::error_code lastError() noexcept {
    const DWORD code = GetLastError();
    return {static_cast<int>(code), std::system_category()};
}
}

LogFile::~LogFile() {
    close();
}

std::error_code LogFile::open(const std::filesystem::path& path) noexcept {
    if (handle_) {
        return std::make_error_code(std::errc::device_or_resource_busy);
    }
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                                    nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return lastError();
    }
    handle_ = file;
    return {};
}

std::error_code LogFile::write(std::string_view bytes) noexcept {
    if (!handle_ || bytes.size() > std::numeric_limits<DWORD>::max()) {
        return std::make_error_code(std::errc::invalid_argument);
    }
    DWORD written = 0;
    if (!WriteFile(handle_, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr)) {
        return lastError();
    }
    if (written != bytes.size()) {
        return std::make_error_code(std::errc::io_error);
    }
    return {};
}

std::error_code LogFile::close() noexcept {
    if (const HANDLE file = std::exchange(handle_, nullptr); file && !CloseHandle(file)) {
        return lastError();
    }
    return {};
}

bool writeConsole(bool errorStream, std::string_view text) noexcept {
    if (text.size() > std::numeric_limits<DWORD>::max()) {
        return false;
    }
    const HANDLE stream = GetStdHandle(errorStream ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
    DWORD written = 0;
    return stream && stream != INVALID_HANDLE_VALUE &&
           WriteFile(stream, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) &&
           written == text.size();
}

unsigned long logThreadId() noexcept {
    return GetCurrentThreadId();
}
}
