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
