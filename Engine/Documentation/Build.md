# Building Custard Engine on Windows

Use Visual Studio 2026 with MSVC, the Windows SDK and CMake 4.2 or newer.
The Visual Studio 2026 generator first appeared in CMake 4.2.

To add a Windows Terminal shortcut, run this once from the repository root:

```powershell
pwsh -NoProfile -File .\Tools\Install-BuildTab.ps1 -Install
```

Reopen Windows Terminal and choose **Custard Engine - Build** from the
new-tab menu. The tab clears the visible screen before drawing the menu.
After a successful build, the menu shows the result above the prompt.
Scroll up for the full build output. Choose another build or enter `0`
to return to the PowerShell prompt.

From the repository root in PowerShell 7.2 or later, run the build menu:

```powershell
.\Tools\Build.ps1
```

Choose MSVC or Clang, then Debug or Release. The menu also offers all four
builds. For a repeatable command without a prompt, use:

```powershell
.\Tools\Build.ps1 -Compiler MSVC -Configuration Debug
.\Tools\Build.ps1 -Compiler Clang -Configuration Release
.\Tools\Build.ps1 -Compiler Clang -Configuration All
.\Tools\Build.ps1 -All
```

The script finds Visual Studio 2026 and sets up its x64 tools in a child
process. It stops on the first failed command. Each compiler has its own
build directory. Switching configurations does not require a clean build.

| Compiler | CMake generator | Build directory |
| --- | --- | --- |
| MSVC | Visual Studio 2026 | `Engine/Saved/CMake/MSVC` |
| Clang (`clang-cl`) | Ninja Multi-Config | `Engine/Saved/CMake/Clang` |

The build script refreshes the root `CustardEngine.slnx` after an MSVC build.
Open that file in Visual Studio. CMake keeps its original solution beside
the generated project files. If you configure directly with CMake, use
the solution in `Engine/Saved/CMake/MSVC` or run the script to refresh
the root copy. Clang uses Ninja and does not generate a solution.

Executables, DLLs and linker symbols go to
`Engine/Binaries/Win64/<compiler>/<configuration>`. For example, a Debug
executable built with Clang goes to `Engine/Binaries/Win64/Clang/Debug`.
These directories appear when a target produces those files.

Clang needs the Visual Studio Clang compiler component, Ninja and the
Windows SDK. It uses the Windows linker without requiring the separate
ClangCL MSBuild integration. For direct CMake commands, use the Visual
Studio 2026 x64 Native Tools Command Prompt:

```powershell
cmake --preset vs-x64
cmake --build --preset debug
cmake --build --preset release
cmake --preset clang-x64
cmake --build --preset clang-debug
cmake --build --preset clang-release
```

For Debug, MSVC embeds debugging information in each object file (`/Z7`).
The linker still produces a PDB for Visual Studio. This avoids the compiler
database error (C1902) seen with the default `/Zi` setting during setup.
Release does not use this setting.

Run the standalone host diagnostic from the repository root after building.
It checks a deliberately truncated record, then prints the live Platform
snapshot. A failed check or query returns a nonzero exit code.

```powershell
.\Engine\Binaries\Win64\MSVC\Debug\HostTopology.exe
```

Substitute `Clang` or `Release` to run the other builds. If PowerShell cannot
find CMake, try the x64 Native Tools Command Prompt for Visual Studio 2026.

## Window lifecycle diagnostic

CMake looks for a Windows x64 SDL3 development package (3.2 or later).
If you already have one, set `$env:SDL3_ROOT` to its installation prefix
before the first configuration. To switch a configured build to another
package, set `SDL3_DIR` to the directory containing `SDL3Config.cmake` in
each CMake build tree.

If you need a package, extract the pinned official SDL 3.2.30 VC archive
under `Engine/Saved`. From the repository root in PowerShell:

```powershell
$package = New-Item -ItemType Directory -Force .\Engine\Saved\SDL3
$archive = Join-Path $package.FullName 'SDL3-devel-3.2.30-VC.zip'
Invoke-WebRequest 'https://github.com/libsdl-org/SDL/releases/download/release-3.2.30/SDL3-devel-3.2.30-VC.zip' -OutFile $archive
Expand-Archive -LiteralPath $archive -DestinationPath $package.FullName
pwsh -NoProfile -File .\Tools\Build.ps1 -All
```

The archive includes headers, a CMake config, and the x64 import library
and DLL. The build copies the shared SDL runtime beside each executable.
If CMake cannot find SDL3, it reports that `WindowLifecycle` is unavailable
and still builds `HostTopology`.

```powershell
.\Engine\Binaries\Win64\MSVC\Debug\WindowLifecycle.exe
$LASTEXITCODE
.\Engine\Binaries\Win64\MSVC\Debug\WindowLifecycle.exe --fail-create
$LASTEXITCODE
```

In the normal run, drag a window edge, switch to another app and back,
minimise and restore from the taskbar, then close with the title-bar X.
If a second monitor is available, move the window onto it and check the
display ID and scale. The console prints each observed transition. A clean
close returns 0. The controlled failure requests a modal window without a
parent and should report the original SDL creation error and exit 1.

## Standalone logger diagnostic

Build all four configurations, then run the console diagnostic with an
absolute engine root. SDL3 is optional for this target.

```powershell
pwsh -NoProfile -File .\Tools\Build.ps1 -All
$engineRoot = (Resolve-Path .\Engine).Path
.\Engine\Binaries\Win64\MSVC\Debug\LogDiagnostic.exe -EngineRoot $engineRoot
$LASTEXITCODE
```

Substitute `Release` or `Clang` for the other configurations. From another
working directory, use the absolute executable path and the same
`-EngineRoot` value.

The diagnostic prints the actual paths under `Engine/Logs` and reads them
back to verify sequence order, producer IDs, severity, category, context
and source location. It reports memory usage, block reuse, filtering and
loss counters. Two emergency lines on stderr are expected during its
controlled saturation test. The failed-open case uses the actual
filesystem. The writer failure is injected. Exit 0 means the checks
passed, including the expected failures. See the [logging design](Logging.md)
for the queue budget and the scope of the Fatal wait deadline.
