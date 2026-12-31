// --- Custard Engine header v1 ---
// File: Engine/Source/Core/C_Log.h
// Author: Nigel
// Created: 2026-12-31
// Modified: 2026-12-31
// Copyright: © 2026 Coding Custard Studios
// SHA-256: adb0d5b64500e15e412046a12897710b983f7f85b20d0dcc789d12018514c5d6
// --- End Custard Engine header ---

// The application owns C_Log and controls its lifetime. Producers submit
// formatted records from any thread, then a dedicated consumer writes them
// through Platform. LogDiagnostic checks the queue and the resulting file
// without starting a window or the engine.
#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <memory>
#include <new>
#include <optional>
#include <source_location>
#include <span>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>

namespace custard::core {
// Ordered from most urgent to least urgent for the counters below.
enum class Severity { Fatal, Error, Warn, Info, Debug, Trace };

struct LogContext {
    std::string_view name;  // Borrowed field name, copied into the record during submission.
    std::string_view value; // Borrowed field value, copied during submission.
};

struct LogOptions {
    std::size_t budgetBytes = 64 * 1024; // Upper bound on owned queue block storage.
    std::size_t reserveBlocks = 8;      // Concurrent slots reserved for Fatal and Error.
    bool warn = true;                    // Enables Warn for the life of this owner.
    bool info = true;                    // Enables Info for the life of this owner.
    bool debug = true;                   // Enables Debug when compiled in.
    bool trace = true;                   // Enables Trace when compiled in.
};

struct LogError {
    const char* operation; // Static operation name, valid after shutdown.
    std::error_code code; // Native error when supplied by Platform, otherwise a standard condition.
    std::filesystem::path path{}; // Attempted destination when start fails, otherwise empty.
};

enum class Admission {
    Accepted, Filtered, Full, Oversized, Unavailable, AllocationFailed, FormatFailed
};

struct Submission {
    Admission outcome;     // Decision made once for this call.
    std::uint64_t sequence; // File order for an accepted record, zero otherwise.
};

struct FatalResult {
    Submission submission;        // Admission outcome for the real Fatal record.
    std::optional<LogError> error; // Wait, writer or admission error if delivery was not confirmed.
};

struct LogStats {
    std::size_t allocatedBytes{}; // All allocated blocks, including retained free storage.
    std::size_t peakBytes{};      // Greatest allocatedBytes during this run.
    std::size_t queued{};         // Records waiting for the consumer.
    std::size_t peakQueued{};     // Greatest queue depth during this run.
    std::size_t inFlight{};       // Records owned by a write outside the queue mutex.
    std::size_t retained{};       // Free blocks kept for reuse until shutdown.
    std::uint64_t reused{};        // Admissions served from retained blocks.
    std::uint64_t accepted{};      // Last assigned sequence, also the number of admissions.
    std::uint64_t completed{};     // Records in batches confirmed written in full.
    std::array<std::uint64_t, 6> filtered{}; // By Severity, including calls compiled out.
    std::array<std::uint64_t, 6> full{};     // By Severity, including reserve rejections.
    std::array<std::uint64_t, 6> oversized{}; // By Severity, record would not fit a block.
    std::array<std::uint64_t, 6> unavailable{}; // By Severity, inactive or failed writer.
    std::array<std::uint64_t, 6> allocationFailed{}; // By Severity, block or formatter allocation failed.
    std::array<std::uint64_t, 6> formatFailed{}; // By Severity, formatter reported a runtime error.
    std::array<std::uint64_t, 6> writeFailed{}; // By Severity, accepted but unconfirmed after writer failure.
    std::uint64_t emergencyAttempts{}; // Direct stderr attempts with a known result.
    std::uint64_t emergencyFailures{}; // Attempts that failed or wrote fewer bytes than requested.
};

template<class... Args>
struct LogFormat {
    std::format_string<Args...> format; // Validated at compile time against the caller's argument types.
    std::source_location caller;      // Captured at the implicit conversion in the caller's expression.

    // Accepts a compile-time format and saves its call site unless explicitly supplied.
    template<class Text>
    consteval LogFormat(const Text& text, std::source_location where = std::source_location::current())
        : format(text), caller(where) {}
};

class C_Log {
public:
    // Creates an inactive owner and copies the immutable configuration.
    explicit C_Log(LogOptions options = {});
    // Drains and releases resources if still running. Call shutdown explicitly
    // to receive writer and close errors.
    ~C_Log();
    C_Log(const C_Log&) = delete;
    C_Log& operator=(const C_Log&) = delete;

    // On the owner thread, open a new file under the absolute engine root
    // and start the consumer. Returns its path or an error. Serialize this
    // call with shutdown and start once.
    std::variant<std::filesystem::path, LogError> start(const std::filesystem::path& engineRoot);

    // Submit a formatted record. Category, context and arguments may be
    // temporary. Returns an admission, including for a nonblocking Fatal sample.
    template<Severity severity, class... Args>
    Submission submit(std::string_view category, std::span<const LogContext> context,
                      LogFormat<std::type_identity_t<Args>...> format, Args&&... args) {
#ifndef CUSTARD_DEBUG_LOGS
        static_assert(severity != Severity::Debug && severity != Severity::Trace,
                      "Use CUSTARD_LOG_DEBUG and CUSTARD_LOG_TRACE for development logging");
#endif
        if (!enabled(severity)) {
            return countFiltered(severity);
        }
        char message[recordBytes];
        try {
            const auto result = std::format_to_n(message, sizeof(message), format.format,
                                                 std::forward<Args>(args)...);
            if (result.size > static_cast<std::ptrdiff_t>(sizeof(message))) {
                return reject(severity, Admission::Oversized);
            }
            return enqueue(severity, category, context, format.caller,
                           {message, static_cast<std::size_t>(result.size)});
        } catch (const std::format_error&) {
            return reject(severity, Admission::FormatFailed);
        } catch (const std::bad_alloc&) {
            return reject(severity, Admission::AllocationFailed);
        }
    }

    // Submit real Fatal and wait for its sequence up to the deadline. Returns
    // the admission and any delivery error. Attempts direct stderr on failure.
    template<class... Args>
    FatalResult fatal(std::chrono::milliseconds timeout, std::string_view category,
                      std::span<const LogContext> context,
                      LogFormat<std::type_identity_t<Args>...> format, Args&&... args) {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        return finishFatal(submit<Severity::Fatal>(category, context, format, std::forward<Args>(args)...),
                           deadline);
    }

    // Counts one disabled Debug/Trace call without evaluating its arguments.
    Submission countFiltered(Severity severity);
    // Waits for all records accepted at entry to be written. Returns a writer
    // error if they could not be confirmed. Does not guarantee durable storage.
    std::optional<LogError> flush();
    // On the owner thread, stop admissions, drain and join, then close the
    // file and release blocks. Returns the first failure, including on repeat.
    std::optional<LogError> shutdown();
    // Copies the current counters under the queue mutex without logging.
    LogStats stats() const;
    // Returns the charged bytes per block, including record metadata.
    static std::size_t blockBytes() noexcept;

private:
    static constexpr std::size_t recordBytes = 1024; // Max serialized record before sequence and newline.
    struct State;
    std::unique_ptr<State> state_; // Owns the queue, consumer and file for the logger lifetime.

    // Reads the fixed options and build configuration for the given severity.
    bool enabled(Severity severity) const noexcept;
    // Copies a complete record into the FIFO and returns its admission decision.
    Submission enqueue(Severity severity, std::string_view category, std::span<const LogContext> context,
                       std::source_location caller, std::string_view message);
    // Counts a rejection and attempts emergency stderr if the severity requires it.
    Submission reject(Severity severity, Admission reason);
    // Waits for the admitted Fatal sequence or attempts fallback at the deadline.
    FatalResult finishFatal(Submission submission, std::chrono::steady_clock::time_point deadline);

    friend struct LogDiagnosticAccess; // Lets the standalone diagnostic stall or fail the writer.
    // Installs a diagnostic callback before start. Runs outside the queue mutex.
    void setWriteProbe(void* context, std::error_code (*probe)(void*) noexcept);
};
}

#ifdef CUSTARD_DEBUG_LOGS
#define CUSTARD_LOG_DEBUG(logger, ...) (logger).submit<::custard::core::Severity::Debug>(__VA_ARGS__)
#define CUSTARD_LOG_TRACE(logger, ...) (logger).submit<::custard::core::Severity::Trace>(__VA_ARGS__)
#else
#define CUSTARD_LOG_DEBUG(logger, ...) (logger).countFiltered(::custard::core::Severity::Debug)
#define CUSTARD_LOG_TRACE(logger, ...) (logger).countFiltered(::custard::core::Severity::Trace)
#endif
