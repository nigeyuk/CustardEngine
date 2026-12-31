# Custard Engine

Coding Custard Studios' Windows game engine, written in C++20. The first
milestone is a single SDL3 window showing a startup log that also goes to
disk. The build system is ready; the engine executable is not yet implemented.

## Build

Run from the repository root to choose MSVC or Clang and Debug or Release:

```powershell
pwsh -NoProfile -File .\Tools\Build.ps1
```

See the [Windows build guide](Engine/Documentation/Build.md) for command-line
options. After an MSVC build, open `CustardEngine.slnx` at the root in Visual
Studio. The solution is generated, not a file to edit or commit.

## Engine layout

| Directory | Purpose |
| --- | --- |
| `Engine/Binaries` | Generated executables, DLLs and linker symbols. |
| `Engine/Build` | Build definitions and packaging inputs, not compiler output. |
| `Engine/Config` | Shared engine defaults. |
| `Engine/Content` | Assets supplied with the engine. |
| `Engine/Documentation` | Build guide, handoff and system notes. |
| `Engine/Logs` | Local [C_Log](Engine/Documentation/Logging.md) files, created at runtime and ignored by Git. |
| `Engine/Plugins` | Optional engine extensions. |
| `Engine/Programs` | Standalone engine utilities. |
| `Engine/Saved` | Local logs, caches and generated CMake projects. |
| `Engine/Shaders` | Shader source files. |
| `Engine/Source` | C++ implementation files (`.cpp`) and headers (`.h`). |

Keep repository tools in `Tools/` and the CMake entry points at the root.
Git ignores generated content in Binaries and Saved. Empty folders contain
a `.gitkeep` placeholder so they survive a fresh checkout.
