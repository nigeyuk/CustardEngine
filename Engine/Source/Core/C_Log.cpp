// --- Custard Engine header v1 ---
// File: Engine/Source/Core/C_Log.cpp
// Author: Nigel
// Created: 2026-12-31
// Modified: 2026-12-31
// Copyright: © 2026 Coding Custard Studios
// SHA-256: 0c31a16b2e04dcafda5d288a199f7c045cac423a1f492c59f31cb1f925366e62
// --- End Custard Engine header ---

// C_Log owns the FIFO, reusable blocks and one writer thread. Producers
// finish serialising their records before taking the queue mutex. The writer
// detaches a batch, writes through Platform and publishes the result before
// returning its blocks for reuse. The owner joins it before closing the file.
#include "C_Log.h"
#include "Platform/LogOutput.h"

#include <algorithm>
#include <charconv>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <thread>

namespace custard::core {
namespace {
constexpr std::array severityNames{"Fatal", "Error", "Warn", "Info", "Debug", "Trace"};
constexpr std::size_t batchRecords = 8;

std::size_t indexOf(Severity severity) noexcept {
    return static_cast<std::size_t>(severity);
}

bool reservedSeverity(Severity severity) noexcept {
    return severity == Severity::Fatal || severity == Severity::Error;
}

auto unixMilliseconds() noexcept {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

class RecordText {
public:
    explicit RecordText(std::span<char> storage) : storage_(storage) {}

    bool append(std::string_view text) {
        if (text.size() > storage_.size() - used_) {
            return false;
        }
        if (!text.empty()) {
            std::memcpy(storage_.data() + used_, text.data(), text.size());
            used_ += text.size();
        }
        return true;
    }

    bool number(std::uint64_t value) {
        auto* begin = storage_.data() + used_;
        const auto end = std::to_chars(begin, storage_.data() + storage_.size(), value);
        if (end.ec != std::errc{}) {
            return false;
        }
        used_ += end.ptr - begin;
        return true;
    }

    bool field(std::string_view text) {
        // Keep one physical line per record and keep structural separators
        // distinct from the caller's text, including in named context.
        for (const char& ch : text) {
            switch (ch) {
            case '\\': if (!append("\\\\")) return false; break;
            case '\r': if (!append("\\r")) return false; break;
            case '\n': if (!append("\\n")) return false; break;
            case '\t': if (!append("\\t")) return false; break;
            case '\0': if (!append("\\0")) return false; break;
            case '|':  if (!append("\\|")) return false; break;
            case '=':  if (!append("\\=")) return false; break;
            default:   if (!append({&ch, 1})) return false; break;
            }
        }
        return true;
    }

    std::string_view view() const { return {storage_.data(), used_}; }

private:
    std::span<char> storage_; // Borrows the producer's bounded serialization buffer.
    std::size_t used_ = 0;   // Length of serialized bytes currently held in that buffer.
};
}

struct C_Log::State {
    struct Block {
        Block* next = nullptr; // Links the owner-managed FIFO or spare list.
        std::uint64_t sequence; // Assigned under the mutex on admission.
        Severity severity;      // Retained for loss accounting if the batch fails.
        std::size_t length;     // Number of valid bytes in text.
        char text[recordBytes]; // Serialized record copied into this block.
    };

    explicit State(LogOptions configuration) : options(configuration) {}

    const LogOptions options;       // Immutable budget and filters for this owner.
    platform::LogFile file;         // Opened by the owner, written by the consumer, closed after join.
    std::thread writer;              // Joined once by the owner at shutdown.
    mutable std::mutex mutex;       // Guards admission, queue ownership, failures and counters.
    std::condition_variable changed; // Wakes the writer for work and flush callers for completion.
    LogStats counters;              // Updated under mutex, including during batch completion.
    Block* first = nullptr;         // First queued block, detached by the consumer.
    Block* last = nullptr;          // Last queued block, used to append in admission order.
    Block* spare = nullptr;         // Free blocks retained under the same allocation budget.
    bool started = false;           // Set on successful start and kept for the life of this owner.
    bool accepting = false;         // Cleared at shutdown or on the first writer failure.
    std::optional<LogError> failure; // First write or close error, retained through shutdown.
    void* probeContext = nullptr;   // Borrowed diagnostic context, valid until the writer joins.
    std::error_code (*writeProbe)(void*) noexcept = nullptr; // Optional diagnostic hook, set before start.

    // Receives a block that has finished its only current use.
    void recycle(Block* block) noexcept {
        block->next = spare;
        spare = block;
        ++counters.retained;
    }

    // Removes the queue head while the caller holds the mutex.
    Block* pop() noexcept {
        Block* block = first;
        first = block->next;
        if (!first) {
            last = nullptr;
        }
        --counters.queued;
        return block;
    }

    // Counts a rejected record. The caller holds the mutex.
    void countRejection(Severity severity, Admission reason) noexcept {
        const auto index = indexOf(severity);
        switch (reason) {
        case Admission::Full: ++counters.full[index]; break;
        case Admission::Oversized: ++counters.oversized[index]; break;
        case Admission::Unavailable: ++counters.unavailable[index]; break;
        case Admission::AllocationFailed: ++counters.allocationFailed[index]; break;
        case Admission::FormatFailed: ++counters.formatFailed[index]; break;
        default: break;
        }
    }

    // Writes one static, preallocated message without locking the queue.
    void emergency(std::string_view text) {
        const bool delivered = platform::writeConsole(true, text);
        std::lock_guard lock(mutex);
        ++counters.emergencyAttempts;
        if (!delivered) {
            ++counters.emergencyFailures;
        }
    }

    // Runs only on the consumer. File I/O and the test probe run after releasing mutex.
    void consume() {
        std::array<Block*, batchRecords> batch;
        // Each line has a sequence (at most 20 digits), a separator and a newline.
        std::array<char, batchRecords * (recordBytes + 24)> output;
        for (;;) {
            std::size_t batchSize = 0;
            {
                std::unique_lock lock(mutex);
                changed.wait(lock, [this] { return first || !accepting; });
                if (!first) {
                    return;
                }
                while (first && batchSize < batch.size()) {
                    batch[batchSize++] = pop();
                }
                counters.inFlight = batchSize;
            }

            char* end = output.data();
            for (const Block* block : std::span(batch.data(), batchSize)) {
                end = std::to_chars(end, output.data() + output.size(), block->sequence).ptr;
                *end++ = '|';
                std::memcpy(end, block->text, block->length);
                end += block->length;
                *end++ = '\n';
            }
            const auto injected = writeProbe ? writeProbe(probeContext) : std::error_code{};
            const auto writeError = injected ? injected :
                file.write({output.data(), static_cast<std::size_t>(end - output.data())});
            {
                std::lock_guard lock(mutex);
                // Confirm a batch only after its entire write succeeds. A
                // partial OS write may leave unconfirmed bytes at the end.
                if (writeError) {
                    failure = LogError{"Write log batch", writeError};
                    accepting = false;
                } else {
                    counters.completed += batchSize;
                }
                for (Block* block : std::span(batch.data(), batchSize)) {
                    if (writeError) {
                        ++counters.writeFailed[indexOf(block->severity)];
                    }
                    recycle(block);
                }
                counters.inFlight = 0;
                if (writeError) {
                    while (first) {
                        Block* block = pop();
                        ++counters.writeFailed[indexOf(block->severity)];
                        recycle(block);
                    }
                }
            }
            changed.notify_all();
            if (writeError) {
                return;
            }
        }
    }
};

C_Log::C_Log(LogOptions options) : state_(std::make_unique<State>(options)) {}

C_Log::~C_Log() {
    shutdown();
}

std::size_t C_Log::blockBytes() noexcept {
    return sizeof(State::Block);
}

std::variant<std::filesystem::path, LogError> C_Log::start(const std::filesystem::path& engineRoot) {
    State& state = *state_;
    if (state.started || !engineRoot.is_absolute() || state.options.budgetBytes < blockBytes() ||
        state.options.reserveBlocks >= state.options.budgetBytes / blockBytes()) {
        return LogError{"Start logger", std::make_error_code(std::errc::invalid_argument), engineRoot};
    }
    const auto directory = engineRoot / "Logs";
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) {
        return LogError{"Create log directory", error, directory};
    }
    const auto startedAt = unixMilliseconds();
    std::filesystem::path path;
    // CREATE_NEW is the authority even if another process chooses the same name.
    for (int attempt = 0; attempt < 128; ++attempt) {
        path = directory / std::format("Custard-{}-{}.log", startedAt, attempt);
        error = state.file.open(path);
        if (error != std::errc::file_exists) {
            break;
        }
    }
    if (error) {
        return LogError{"Open new log file", error, path};
    }

    std::unique_lock lock(state.mutex);
    state.accepting = true;
    try {
        state.writer = std::thread([&state] { state.consume(); });
    } catch (const std::system_error& failure) {
        state.accepting = false;
        lock.unlock();
        state.file.close();
        return LogError{"Start log writer", failure.code(), path};
    }
    state.started = true;
    return path;
}

bool C_Log::enabled(Severity severity) const noexcept {
    const auto& options = state_->options;
    switch (severity) {
    case Severity::Fatal:
    case Severity::Error: return true;
    case Severity::Warn: return options.warn;
    case Severity::Info: return options.info;
    case Severity::Debug: return options.debug;
    case Severity::Trace: return options.trace;
    }
    return false;
}

Submission C_Log::countFiltered(Severity severity) {
    std::lock_guard lock(state_->mutex);
    ++state_->counters.filtered[indexOf(severity)];
    return {Admission::Filtered, 0};
}

Submission C_Log::reject(Severity severity, Admission reason) {
    {
        std::lock_guard lock(state_->mutex);
        state_->countRejection(severity, reason);
    }
    if (reservedSeverity(severity)) {
        state_->emergency("C_Log emergency: Error/Fatal record was rejected\n");
    }
    return {reason, 0};
}

Submission C_Log::enqueue(Severity severity, std::string_view category, std::span<const LogContext> context,
                          std::source_location caller, std::string_view message) {
    char buffer[recordBytes];
    RecordText record(buffer);
    if (!record.append("unix_ms=") || !record.number(unixMilliseconds()) ||
        !record.append("|thread=") || !record.number(platform::logThreadId()) ||
        !record.append("|severity=") || !record.append(severityNames[indexOf(severity)]) ||
        !record.append("|category=") || !record.field(category) ||
        !record.append("|file=") || !record.field(caller.file_name()) ||
        !record.append("|line=") || !record.number(caller.line()) ||
        !record.append("|function=") || !record.field(caller.function_name()) ||
        !record.append("|message=") || !record.field(message)) {
        return reject(severity, Admission::Oversized);
    }
    for (const auto& field : context) {
        if (!record.append("|ctx.") || !record.field(field.name) ||
            !record.append("=") || !record.field(field.value)) {
            return reject(severity, Admission::Oversized);
        }
    }

    State& state = *state_;
    std::unique_lock lock(state.mutex);
    const auto capacity = state.options.budgetBytes / blockBytes();
    const auto limit = reservedSeverity(severity) ? capacity : capacity - state.options.reserveBlocks;
    Admission reason = Admission::Unavailable;
    if (state.accepting) {
        reason = Admission::Full;
        if (state.counters.queued + state.counters.inFlight < limit) {
            auto* block = state.spare;
            if (block) {
                state.spare = block->next;
                --state.counters.retained;
                ++state.counters.reused;
            } else {
                block = new (std::nothrow) State::Block;
                if (block) {
                    state.counters.allocatedBytes += blockBytes();
                    state.counters.peakBytes = state.counters.allocatedBytes;
                }
            }
            if (block) {
                block->next = nullptr;
                const auto sequence = ++state.counters.accepted;
                block->sequence = sequence;
                block->severity = severity;
                block->length = record.view().size();
                std::memcpy(block->text, record.view().data(), block->length);
                if (state.last) {
                    state.last->next = block;
                } else {
                    state.first = block;
                }
                state.last = block;
                ++state.counters.queued;
                state.counters.peakQueued = std::max(state.counters.peakQueued, state.counters.queued);
                lock.unlock();
                state.changed.notify_all();
                return {Admission::Accepted, sequence};
            }
            reason = Admission::AllocationFailed;
        }
    }
    lock.unlock();
    return reject(severity, reason);
}

FatalResult C_Log::finishFatal(Submission submission, std::chrono::steady_clock::time_point deadline) {
    State& state = *state_;
    if (submission.outcome != Admission::Accepted) {
        std::lock_guard lock(state.mutex);
        return {submission, state.failure.value_or(
            LogError{"Admit Fatal record", std::make_error_code(std::errc::operation_canceled)})};
    }
    std::unique_lock lock(state.mutex);
    const bool finished = state.changed.wait_until(lock, deadline, [&] {
        return state.counters.completed >= submission.sequence || state.failure.has_value();
    });
    if (state.counters.completed >= submission.sequence) {
        return {submission, {}};
    }
    const auto error = finished ? *state.failure :
        LogError{"Wait for Fatal write", std::make_error_code(std::errc::timed_out)};
    lock.unlock();
    state.emergency("C_Log emergency: Fatal record write was not confirmed\n");
    return {submission, error};
}

std::optional<LogError> C_Log::flush() {
    State& state = *state_;
    std::unique_lock lock(state.mutex);
    if (!state.started) {
        return LogError{"Flush log", std::make_error_code(std::errc::operation_not_permitted)};
    }
    const auto target = state.counters.accepted;
    state.changed.wait(lock, [&] { return state.counters.completed >= target || state.failure; });
    return state.failure;
}

std::optional<LogError> C_Log::shutdown() {
    State& state = *state_;
    {
        std::lock_guard lock(state.mutex);
        state.accepting = false;
    }
    state.changed.notify_all();
    if (state.writer.joinable()) {
        state.writer.join();
    }
    const auto closeError = state.file.close();
    std::lock_guard lock(state.mutex);
    if (closeError && !state.failure) {
        state.failure = LogError{"Close log file", closeError};
    }
    while (state.spare) {
        auto* block = state.spare;
        state.spare = block->next;
        delete block;
    }
    state.counters.retained = 0;
    state.counters.allocatedBytes = 0;
    return state.failure;
}

LogStats C_Log::stats() const {
    std::lock_guard lock(state_->mutex);
    return state_->counters;
}

void C_Log::setWriteProbe(void* context, std::error_code (*probe)(void*) noexcept) {
    state_->probeContext = context;
    state_->writeProbe = probe;
}
}
