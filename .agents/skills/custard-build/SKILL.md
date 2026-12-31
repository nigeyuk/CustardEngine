---
name: custard-build
description: "Configure and verify Custard Engine on Windows with CMake, Visual Studio 2026 and MSVC. Use for Debug or Release builds, missing tools, SDK detection, linker errors, C1902 and missing debug symbols. Do not add engine features."
---

# Diagnose a Windows build

Read `AGENTS.md`, `Docs/Build.md`, `CMakePresets.json` and `CMakeLists.txt`.
Check the current targets before promising an executable. Preserve existing
presets and local settings. Do not delete a build tree to hide a failure.

## Establish the baseline

From the root, use PowerShell. Check each command's exit code before continuing.

```powershell
Get-Command cmake -All
cmake --version
cmake --list-presets=all
cmake --preset vs-x64
cmake --build --preset debug
cmake --build --preset release
```

If CMake is missing in this shell, check the Visual Studio x64 Native Tools
prompt or the installed Visual Studio CMake executable. Use its full path
for this run rather than editing PATH. Check that the generator and version
match the project before changing anything.

## Isolate the first failure

- **Configure:** Check the selected generator, architecture, SDK and compiler
  in the output and the preset's `CMakeCache.txt`. Check whether the cache
  points to a different checkout. Use a separate build directory for a clean
  comparison rather than erasing local work.
- **Compile:** Read the first error and its source location. For C1902,
  verify that the Debug target uses embedded symbols (`/Z7`), not `/Zi`.
  Check the generated project and compiler command before changing flags.
- **Link or launch:** Identify the missing symbol or runtime dependency.
  Check the actual target, architecture and configuration. Do not treat
  a successful link as proof that a window opened.

Report the exact commands, first useful error, and the result for each
configuration. If there is no executable target, say that only project
generation and the build rules were checked. If there is one, identify the
actual binary and any PDB. Report runtime and debugger checks separately.
