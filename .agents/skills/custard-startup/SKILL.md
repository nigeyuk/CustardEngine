---
name: custard-startup
description: "Implement or verify Custard Engine's first SDL3 window, startup sequence, mirrored file log, build and system information, and shutdown. Use for missing log lines, window failures, severity samples or boot diagnostics. Stop before Direct3D."
---

# Verify the first window

Read `AGENTS.md` and the current startup code. Work only on the requested
part. Check which SDL3 version and headers the project actually uses. If the
dependency is missing, identify the gap rather than guessing an installation.

## Trace one startup

1. Make the file log available before the first window attempt. Keep window
   creation the first reported startup check. If the log cannot open, report
   the path and reason through an available fallback. Never claim a file was
   written when it was not.
2. Check the real SDL results. Capture an SDL error immediately after the
   failing call, before cleanup can change it. On failure, record the reason
   in the file and release only resources that were acquired. Do not wait on
   a window that never opened.
3. On success, send the same formatted entries to the window and file.
   Record the build system, configuration, compiler and target, followed by
   OS, RAM, CPU model, physical cores and logical processors. Keep physical
   cores distinct from logical processors. Label missing values unavailable.
4. Label Debug, Info, Warning, Error and Fatal entries as samples. Confirm
   that execution continues after the Fatal sample. Do not weaken handling
   of genuine fatal errors to make the demonstration work.
5. Process the close event, release the window and SDL resources, then
   flush and close the log. Keep the shutdown result available in the file.

## Collect evidence

- Compare the visible startup entries with the corresponding file lines
  from the same run. Record the log path and any discrepancy.
- Exercise one controlled failure in a test or isolated run. Check the
  recorded reason, exit status and cleanup. Distinguish a simulated failure
  from a real SDL failure. Never ship a hard-coded pass or failure.
- Give Nigel a breakpoint at the window result check and another at the
  log write. Name the actual variables to inspect. If the environment cannot
  display a window, report the visual check as unverified.

Stop for Nigel's review. Do not add a graphics device, swap chain, shaders
or a scene system as part of this milestone.
