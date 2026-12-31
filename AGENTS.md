# Custard Engine — working with Nigel

Read this file at the start of every task. Check for more specific instructions
in the directories you touch. Read the current files and inspect Git status
before editing. Preserve Nigel's changes. Tell him before replacing an existing
file with a fresh implementation rather than editing it in place.

## Project decisions

Coding Custard Studios is building a small, original Windows game engine for
Nigel's first game. He wants to be able to read, debug and change it himself.
Use **C++20**, CMake with Debug and Release presets, MSVC and Visual Studio.
Use `.cpp` for first-party C++ implementation files and `.h` for headers.
Do not use alternate extensions such as `.cc`, `.cxx` or `.hpp`.
Follow the [build instructions](Engine/Documentation/Build.md). Use SDL3 for windowing and
Direct3D for graphics. Agree on the Direct3D version before using it.

[The handoff](Engine/Documentation/Custard_Engine_Handoff.pdf) describes the restart. The
language choice above supersedes its open question. Do not revive the old
Vulkan or Linux plan, or build systems just because an old diagram names them.

## Directory layout

The repository root is CustardEngine. Keep engine code in `Engine/Source`,
engine documentation in `Engine/Documentation` and build inputs in
`Engine/Build`. Leave the existing developer scripts in `Tools/` so the
Windows Terminal shortcuts continue to work. Follow the [layout](README.md).

Never create directories named `out` or `buildout`. Use the presets for
generated CMake files under `Engine/Saved/CMake` and binaries under
`Engine/Binaries/Win64`. Do not hand-edit or commit generated solutions,
logs, caches or binaries.

## Keep changes small and readable

- Work on the requested slice only. Before a substantial change, explain the
  intended behaviour and which files will change. Prefer a short, traceable
  call sequence over a framework, class hierarchy or generic abstraction.
- Start with Platform for OS and SDL3 calls. **C_Log belongs to Core** and
  uses Platform for native file and console output. Follow the
  [logging design](Engine/Documentation/Logging.md). Platform services return
  typed errors to their callers and never depend on Core to report an error.
- Use clear names and automatic resource cleanup. Make it easy to see who
  owns a resource and what happens when startup stops halfway through.
- Add a useful diagnostic with each feature. Check a real failure path as
  well as success. Never print a pass without checking the result.

## Project skills

Read the matching `SKILL.md` before starting the work. Use the repository's
`.agents/skills/` directory if present, otherwise use `Skills/`. These are
task guides, not permission to start a milestone or skip the final checks.

- `custard-cpp` — write, review or explain a C++ change with Nigel.
- `custard-build` — configure, build or diagnose the Windows toolchain.
- `custard-startup` — implement or verify the SDL3 window and startup log.

## Explain the code where Nigel reads it

Every first-party source, header, script and build file needs a plain-English
introduction at the top, using comments where the format supports them. Say
what the file does, who calls it, which subsystems it uses and how it fits
into the execution path. Use as much space as needed. For formats that forbid
comments, such as JSON, put the explanation in adjacent documentation.

In headers, explain each member beside its declaration: why it exists, who
owns it, when it changes and what it affects. Document each function's purpose,
inputs, result, side effects and failure behaviour at its declaration. In the
implementation, explain non-obvious decisions and cleanup order. Avoid comments
that simply repeat the code. Recheck the explanations in every touched file.

When asked to build the PowerShell header tool, have it maintain author,
creation date, modification date, copyright and SHA-256 of the bytes below
the header. Preserve the original creation date and human-written explanation.
Flag missing explanations rather than generating filler. Do not invent
authorship or copyright details, or rewrite third-party or generated files.

## First milestone: one SDL3 window

Make window creation the first startup check. Have a file log available even
if the window fails to open. On failure, record the reason and exit cleanly.
On success, display the startup log in the window and mirror it to the file.
Report the actual build system, configuration, compiler and target, then OS,
RAM, CPU model, physical cores and logical processors. Label unavailable data
as such rather than guessing.

Show sample entries for Debug, Info, Warning, Error and Fatal in both outputs.
Clearly mark them as samples. The Fatal sample must not terminate the run.
Verify clean shutdown and compare the window output with the file.

**Stop for Nigel's review before starting Direct3D.** Once approved, the next
milestone is to identify the adapter, create a device and swap chain, and
present a solid colour in the same window. Keep the boot log available and
the native calls behind a small engine API. No custom shaders or scene system.

## Before handing back a change

**Run the header tool after every batch of work**, including documentation
and tooling changes. Do this before the final diff review, not just before
a commit. From the repo root, use PowerShell 7.2 or later:

```powershell
pwsh -NoProfile -File .\Tools\Update-Headers.ps1 -Apply -Author 'Nigel' -Copyright '© 2026 Coding Custard Studios'
pwsh -NoProfile -File .\Tools\Update-Headers.ps1 -Check
```

Review the preview first if other work is in progress. The tool scans the
whole repo, including untracked files. If it would change unrelated work,
run only the check and flag the affected paths to Nigel. Fix missing
introductions in your own files and rerun the tool. Do not overwrite
someone else's metadata or report success if the check fails.

Review the diff and check that comments match behaviour. For code changes,
run the relevant builds and tests, including Debug and Release when applicable.
Tell Nigel what changed in each file, how to run it, where to set a breakpoint
and what to inspect there. Report what passed, what failed and what was not
tested. Do not commit or push unless asked.
