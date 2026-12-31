# Task 001 — PL-01: Windows host and CPU topology

**First pass only.** Give Custard a small, read-only way to ask Windows what
machine it is running on. Let Nigel verify the answer in a standalone test
before we connect it to engine startup. Stop for review after this task.

## Before editing

Read the root `AGENTS.md`, the `custard-cpp` and `custard-build` skills, and
the current build files. Check Git status. Preserve the existing work in this
checkout, including untracked files. Do not commit or push.

## Implement

- Add a small query under `Engine/Source/Platform`. Suggested files:
  `HostInfo.h` and `HostInfo.cpp`. Use C++20 and keep Win32 headers, handles
  and native structures inside the implementation. A caller should receive
  a snapshot it owns, not pointers into a temporary Windows buffer.
- Report native host architecture, process pointer width, total physical
  memory in **64-bit bytes**, physical core count and active logical processor
  count. Distinguish native architecture from process bitness. Do not assume
  every core has two threads or that all processors fit in one group.
- Keep the API small. Use the existing Windows x64 build, not a new platform
  framework. Use fixed-width types where the size matters. Return an explicit
  failure with the failed operation and native error code when available.
  Do not substitute guessed counts, zeroes or a fallback CPU model.
- Add a small diagnostic executable under `Engine/Programs` as a separate
  CMake target. It may print the snapshot for testing. **Platform itself
  must not print, log, open a window or depend on Core.** Do not create the
  engine entry point, a general test framework or new dependencies.

## Windows details to check

Use [GetNativeSystemInfo](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-getnativesysteminfo)
for the native architecture and [GlobalMemoryStatusEx](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-globalmemorystatusex)
for total physical memory. Initialise the structure length before querying.

For cores, use [GetLogicalProcessorInformationEx](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-getlogicalprocessorinformationex)
with `RelationProcessorCore`. Handle the initial buffer-size request,
validate each variable-length record against the returned byte count and
advance by its size. Count one physical core per valid core record. For
logical processors, use [GetActiveProcessorCount](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-getactiveprocessorcount)
with `ALL_PROCESSOR_GROUPS`. Capture native errors before another call can
overwrite them.

## Acceptance and handoff

1. Use `pwsh -NoProfile -File .\Tools\Build.ps1 -All`. Run the diagnostic
   from the four existing MSVC/Clang Debug/Release output locations. Show
   actual results, not just the build status. Keep the existing presets.
2. Check that the process is 64-bit, RAM is positive and logical processors
   are at least as numerous as physical cores. Compare the counts with
   Windows Task Manager or `Get-CimInstance Win32_Processor` summed across
   packages. Report discrepancies or unavailable comparisons explicitly.
3. Exercise a controlled failure, such as a truncated topology record in a
   test. Show that it is rejected without reading past the buffer or reporting
   a successful snapshot. Distinguish a synthetic test from a real OS failure.
4. Run the header tool and its check as specified in `AGENTS.md`. Report
   the files changed, the exact command Nigel can run, and a breakpoint at
   the core-counting step with the value he should inspect.

**Stop here.** Leave OS version and CPU model strings for a later PL-01
pass. Do not start any other Platform responsibility or the SDL3 milestone.
