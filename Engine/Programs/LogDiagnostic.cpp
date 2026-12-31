// --- Custard Engine header v1 ---
// File: Engine/Programs/LogDiagnostic.cpp
// Author: Nigel
// Created: 2026-12-31
// Modified: 2026-12-31
// Copyright: © 2026 Coding Custard Studios
// SHA-256: 68750e0a34e55a50d91fb501a14e44f4764c318da8f3d42ac2587ba6070268ef
// --- End Custard Engine header ---

// Nigel runs this console program with an explicit engine root. It owns
// the Core logger, drives producer and writer failure cases, then reads the
// files back to check admission order and content. Status goes straight to
// Platform's console path so logger failures cannot recurse.
#include "Core/C_Log.h"
#include "Platform/LogOutput.h"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <semaphore>
#include <stdexcept>
#include <thread>
#include <vector>

namespace custard::core {
struct LogDiagnosticAccess {
    static void setWriteProbe(C_Log& logger, void* context, std::error_code (*probe)(void*) noexcept) {
        logger.setWriteProbe(context, probe);
    }
};
}

namespace {
using namespace custard::core;
using namespace std::chrono_literals;

void check(bool condition, const char* description) {
    if (!condition) {
        throw std::runtime_error(description);
    }
}

void report(std::string_view text, bool error = false) {
    custard::platform::writeConsole(error, text);
}

std::string pathText(const std::filesystem::path& path) {
    const auto utf8 = path.u8string();
    return {utf8.begin(), utf8.end()};
}

std::string describe(const LogError& error) {
    return std::format("{} failed [{}:{}]: {}{}{}",
                       error.operation, error.code.category().name(), error.code.value(),
                       error.code.message(), error.path.empty() ? "" : " at ", pathText(error.path));
}

std::filesystem::path open(C_Log& logger, const std::filesystem::path& root, std::string_view test) {
    auto result = logger.start(root);
    if (const auto* error = std::get_if<LogError>(&result)) {
        throw std::runtime_error(describe(*error));
    }
    auto path = std::get<std::filesystem::path>(std::move(result));
    report(std::format("{} file: {}\n", test, pathText(path)));
    return path;
}

void success(std::optional<LogError> error) {
    if (error) {
        throw std::runtime_error(describe(*error));
    }
}

std::vector<std::string> readRecords(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    check(file.is_open(), "Could not read the diagnostic log");
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(file, line)) {
        check(!file.eof(), "Log contains a partial final record");
        const auto separator = line.find('|');
        check(separator != std::string::npos, "Record is missing its sequence");
        std::uint64_t sequence = 0;
        const auto parsed = std::from_chars(line.data(), line.data() + separator, sequence);
        check(parsed.ec == std::errc{} && parsed.ptr == line.data() + separator &&
              sequence == lines.size() + 1, "Record sequences are missing, duplicated or out of order");
        lines.push_back(line);
    }
    check(file.eof() && !file.bad(), "Log read did not finish cleanly");
    return lines;
}

struct WriteGate {
    std::binary_semaphore entered{0}; // Released by the writer after detaching the first batch.
    std::binary_semaphore resume{0}; // Released by the owner before any join.
    bool first = true; // Only the consumer changes this flag inside the probe.
    std::error_code injected; // Fixed before start. Applies to the stalled write.

    static std::error_code pause(void* context) noexcept {
        auto& gate = *static_cast<WriteGate*>(context);
        if (!std::exchange(gate.first, false)) {
            return {};
        }
        gate.entered.release();
        gate.resume.acquire();
        return gate.injected;
    }
};

struct ResumeWriter {
    WriteGate& gate;     // Gate stays alive until after the logger joins.
    bool resumed = false; // Only the owner calls release, including on early exit.

    void release() noexcept {
        if (!std::exchange(resumed, true)) {
            gate.resume.release();
        }
    }
    ~ResumeWriter() { release(); }
};

void checkNormal(const std::filesystem::path& root) {
    constexpr std::size_t producerCount = 4;
    constexpr std::size_t recordsPerProducer = 12;
    constexpr std::size_t perRound = producerCount * recordsPerProducer;
    constexpr std::size_t recordCount = 2 * perRound;
    const std::size_t budget = 64 * C_Log::blockBytes();
    C_Log logger({.budgetBytes = budget, .reserveBlocks = 4});
    const auto path = open(logger, root, "Normal");

    check(logger.submit<Severity::Fatal>("Startup", {}, "SAMPLE Fatal").outcome == Admission::Accepted,
          "Fatal sample did not continue");
    check(logger.submit<Severity::Error>("Platform", {}, "SAMPLE Error").outcome == Admission::Accepted,
          "Error sample rejected");
    check(logger.submit<Severity::Warn>("Platform", {}, "SAMPLE Warn").outcome == Admission::Accepted,
          "Warn sample rejected");
    std::array context{LogContext{"phase", "boot|sample"}};
    const auto infoLine = __LINE__ + 1;
    const auto info = logger.submit<Severity::Info>("Startup", context, "SAMPLE Info {}", std::string("owned"));
    check(info.outcome == Admission::Accepted, "Info sample rejected");

    int evaluated = 0;
    const auto debug = CUSTARD_LOG_DEBUG(logger, "Startup", {}, "SAMPLE Debug {}", ++evaluated);
    const auto trace = CUSTARD_LOG_TRACE(logger, "Startup", {}, "SAMPLE Trace {}", ++evaluated);
#ifdef CUSTARD_DEBUG_LOGS
    check(evaluated == 2 && debug.outcome == Admission::Accepted && trace.outcome == Admission::Accepted,
          "Debug/Trace did not run in Debug");
#else
    check(evaluated == 0 && debug.outcome == Admission::Filtered && trace.outcome == Admission::Filtered,
          "Debug/Trace arguments ran outside Debug");
#endif
    report(std::format("Debug/Trace argument evaluations: {}\n", evaluated));
    const auto oversized = logger.submit<Severity::Info>("Startup", {}, "{}", std::string(1200, 'x'));
    check(oversized.outcome == Admission::Oversized, "Oversized message was not rejected");
    success(logger.flush());

    std::array<Submission, recordCount> admissions{};
    for (std::size_t round = 0; round < 2; ++round) {
        {
            std::array<std::jthread, producerCount> producers;
            for (std::size_t producer = 0; producer < producerCount; ++producer) {
                producers[producer] = std::jthread([&, producer, round] {
                    for (std::size_t n = 0; n < recordsPerProducer; ++n) {
                        const std::size_t id = round * perRound + producer * recordsPerProducer + n;
                        const auto value = std::to_string(id);
                        const std::array named{LogContext{"id", value}};
                        admissions[id] = logger.submit<Severity::Info>("Producer", named, "record {}", id);
                    }
                });
            }
        }
        if (round == 0) {
            success(logger.flush());
        }
    }

    // The final round is intentionally left for shutdown to drain.
    success(logger.shutdown());
    const auto lines = readRecords(path);
    const auto stats = logger.stats();
    check(stats.accepted == recordCount + 4 + evaluated && lines.size() == stats.accepted &&
          stats.completed == stats.accepted && stats.peakBytes <= budget && stats.allocatedBytes == 0 &&
          stats.queued == 0 && stats.inFlight == 0 && stats.retained == 0 && stats.reused > 0 &&
          stats.oversized[static_cast<std::size_t>(Severity::Info)] == 1,
          "Normal totals, cleanup, budget, reuse or oversize accounting failed");
    for (std::size_t id = 0; id < admissions.size(); ++id) {
        const auto result = admissions[id];
        check(result.outcome == Admission::Accepted && result.sequence > 0 && result.sequence <= lines.size(),
              "Producer record was not accepted");
        check(lines[result.sequence - 1].ends_with(std::format("|ctx.id={}", id)),
              "File order did not match accepted producer IDs");
    }
    check(lines[0].find("|severity=Fatal|category=Startup|") != std::string::npos &&
          lines[0].ends_with("|message=SAMPLE Fatal") &&
          lines[1].find("|severity=Error|category=Platform|") != std::string::npos &&
          lines[2].find("|severity=Warn|category=Platform|") != std::string::npos,
          "Sample severity or category missing from the file");
    const auto& infoText = lines[info.sequence - 1];
    check(infoText.find("|severity=Info|category=Startup|") != std::string::npos &&
          infoText.find(std::format("LogDiagnostic.cpp|line={}|function=", infoLine)) != std::string::npos &&
          infoText.ends_with("|message=SAMPLE Info owned|ctx.phase=boot\\|sample"),
          "Category, context, message or original call site missing from the file");
    if (evaluated) {
        check(lines[debug.sequence - 1].find("|severity=Debug|") != std::string::npos &&
              lines[trace.sequence - 1].find("|severity=Trace|") != std::string::npos,
              "Debug or Trace sample missing from file");
    } else {
        check(stats.filtered[4] == 1 && stats.filtered[5] == 1,
              "Compiled-out calls missing from filtered counters");
    }
    report(std::format("Normal verified: accepted={} completed={} peak blocks={} peak queued={} reused={} oversized=1\n",
                       stats.accepted, stats.completed, stats.peakBytes / C_Log::blockBytes(),
                       stats.peakQueued, stats.reused));

    // Exercise exclusive creation against a real existing file, then ask
    // the logger to use the same file as a directory to test startup reporting.
    custard::platform::LogFile exclusive;
    const auto exists = exclusive.open(path);
    check(exists == std::errc::file_exists && readRecords(path) == lines,
          "Exclusive create did not preserve the earlier log");
    C_Log invalid;
    const auto failed = invalid.start(path);
    const auto* error = std::get_if<LogError>(&failed);
    check(error && error->code && error->path == path / "Logs" && invalid.flush().has_value(),
          "Real startup failure did not preserve its original error");
    report(std::format("Real exclusive open failure: [{}:{}]\nReal startup failure: {}\n",
                       exists.category().name(), exists.value(), describe(*error)));
}

void checkSwitches(const std::filesystem::path& root) {
    C_Log logger({.warn = false, .info = false, .debug = false, .trace = false});
    const auto path = open(logger, root, "Filtered");
    check(logger.submit<Severity::Warn>("Switches", {}, "filtered").outcome == Admission::Filtered &&
          logger.submit<Severity::Info>("Switches", {}, "filtered").outcome == Admission::Filtered &&
          CUSTARD_LOG_DEBUG(logger, "Switches", {}, "filtered").outcome == Admission::Filtered &&
          CUSTARD_LOG_TRACE(logger, "Switches", {}, "filtered").outcome == Admission::Filtered,
          "Severity switches did not filter lower severities");
    check(logger.submit<Severity::Fatal>("Switches", {}, "SAMPLE Fatal").outcome == Admission::Accepted &&
          logger.submit<Severity::Error>("Switches", {}, "SAMPLE Error").outcome == Admission::Accepted,
          "Severity switches filtered Fatal or Error");
    success(logger.shutdown());
    const auto stats = logger.stats();
    check(stats.filtered == std::array<std::uint64_t, 6>{0, 0, 1, 1, 1, 1} &&
          stats.completed == 2 && readRecords(path).size() == 2,
          "Filtered counts disagreed with the file");
    report("Severity switches verified: four filtered, Fatal and Error written\n");
}

void checkSaturation(const std::filesystem::path& root) {
    WriteGate gate;
    const std::size_t budget = 4 * C_Log::blockBytes();
    C_Log logger({.budgetBytes = budget, .reserveBlocks = 2});
    ResumeWriter resume{gate};
    LogDiagnosticAccess::setWriteProbe(logger, &gate, WriteGate::pause);
    const auto path = open(logger, root, "Saturation");
    const auto first = logger.submit<Severity::Info>("Reserve", {}, "first");
    check(first.sequence == 1 && gate.entered.try_acquire_for(5s), "Writer did not reach the stall");
    const auto second = logger.submit<Severity::Info>("Reserve", {}, "second");
    const auto low = logger.submit<Severity::Info>("Reserve", {}, "reject normal");
    const auto urgent = logger.submit<Severity::Error>("Reserve", {}, "uses reserve");
    report("Controlled test: a real Fatal request will time out on the paused writer\n");
    const auto before = std::chrono::steady_clock::now();
    const auto fatal = logger.fatal(75ms, "Reserve", {}, "CONTROLLED Fatal timeout test");
    const auto waited = std::chrono::steady_clock::now() - before;
    const auto high = logger.submit<Severity::Error>("Reserve", {}, "reject emergency");
    const auto paused = logger.stats();
    resume.release();
    success(logger.shutdown());
    const auto after = logger.stats();
    const auto lines = readRecords(path);
    check(second.sequence == 2 && low.outcome == Admission::Full && urgent.sequence == 3 &&
          fatal.submission.sequence == 4 && fatal.error && fatal.error->code == std::errc::timed_out &&
          waited >= 75ms && high.outcome == Admission::Full,
          "Reserve policy, high-priority rejection or Fatal deadline failed");
    check(paused.accepted == 4 && paused.completed == 0 && paused.queued == 3 && paused.inFlight == 1 &&
          paused.allocatedBytes == budget && paused.peakBytes == budget &&
          paused.full[1] == 1 && paused.full[3] == 1 && paused.emergencyAttempts == 2 &&
          paused.emergencyFailures == 0 && after.completed == 4 && after.allocatedBytes == 0 &&
          lines.size() == 4 && lines.back().ends_with("|message=CONTROLLED Fatal timeout test"),
          "Saturation losses, fallback attempts, memory or drain did not reconcile");
    report(std::format("Saturation verified: budget={} bytes, queued={} in-flight={} drops=2 "
                       "emergency attempts={} failures={} Fatal wait={} ms drained={}\n",
                       budget, paused.queued, paused.inFlight, paused.emergencyAttempts,
                       paused.emergencyFailures, std::chrono::duration_cast<std::chrono::milliseconds>(waited).count(),
                       after.completed));
}

void checkWriteFailure(const std::filesystem::path& root) {
    WriteGate gate;
    gate.injected = std::make_error_code(std::errc::io_error);
    C_Log logger;
    ResumeWriter resume{gate};
    LogDiagnosticAccess::setWriteProbe(logger, &gate, WriteGate::pause);
    const auto path = open(logger, root, "Injected write failure");
    check(logger.submit<Severity::Info>("WriteFailure", {}, "in-flight").sequence == 1 &&
          gate.entered.try_acquire_for(5s), "Writer did not reach the failure probe");
    check(logger.submit<Severity::Warn>("WriteFailure", {}, "queued").sequence == 2,
          "Queued record missing before failure");
    resume.release();
    const auto flush = logger.flush();
    const auto late = logger.submit<Severity::Info>("WriteFailure", {}, "unavailable");
    const auto shutdown = logger.shutdown();
    const auto stats = logger.stats();
    check(flush && shutdown && flush->code == gate.injected && shutdown->code == gate.injected &&
          std::string_view(flush->operation) == "Write log batch" &&
          late.outcome == Admission::Unavailable && stats.unavailable[3] == 1 &&
          stats.accepted == 2 && stats.completed == 0 && stats.writeFailed[2] == 1 &&
          stats.writeFailed[3] == 1 && stats.allocatedBytes == 0 && readRecords(path).empty(),
          "Injected write failure was not returned or accounted for");
    report(std::format("Injected writer failure verified: {}; accepted=2, lost=2, completed=0\n",
                       describe(*flush)));
}
}

int wmain(int argc, wchar_t* argv[]) {
    if (argc != 3 || std::wstring_view(argv[1]) != L"-EngineRoot") {
        report("Usage: LogDiagnostic -EngineRoot <absolute engine root>\n", true);
        return 2;
    }
    try {
        const std::filesystem::path root(argv[2]);
        checkNormal(root);
        checkSwitches(root);
        checkSaturation(root);
        checkWriteFailure(root);
        report("LogDiagnostic checks passed\n");
        return 0;
    } catch (const std::exception& error) {
        report(std::format("LogDiagnostic failed: {}\n", error.what()), true);
        return 1;
    }
}
