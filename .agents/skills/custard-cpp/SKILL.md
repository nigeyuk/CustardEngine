---
name: custard-cpp
description: "Write, review or explain a small C++20 change in Custard Engine. Use for source and header edits, ownership, subsystem boundaries, failure paths and Visual Studio walkthroughs. For build errors alone use custard-build."
---

# Make the change easy to follow

1. Read the root `AGENTS.md`, the declaration, the implementation and at least
   one caller. If the code does not exist yet, distinguish the proposed call
   sequence from what is already in the checkout.
2. State the one behaviour Nigel should be able to observe. Trace the input
   from the caller to the result. Identify the owner of each resource and the
   point at which it is released, including an early return.
3. Change the smallest useful slice. Keep native details inside their owning
   subsystem. For example, Platform can return an SDL error to the caller;
   it should not import Core just to write a log entry. Avoid adding an
   interface or manager for a hypothetical second implementation.
4. Put the explanation where Nigel will look for it. At the top of a file,
   describe its job, callers and dependencies. Beside each member, explain
   its lifetime and what changes it. At a function declaration, describe
   inputs, result, side effects and failure. In the body, explain decisions
   that the code alone does not reveal.

For example, prefer “The window owns this handle until shutdown. The event
loop borrows it and must stop before the window is destroyed” to “SDL window
pointer.” Use only facts supported by the actual code.

## Walk through the result

- Pick one breakpoint in a real file and name the function and statement.
  Give Nigel the action that reaches it, the variable to inspect and its
  expected value. Include the failure branch if it changes cleanup.
- Explain the change in execution order, not just the order of the diff.
  Separate observed behaviour from predictions. Never claim to have stepped
  through the IDE if you only compiled the code.
- For an explanation-only request, do not change files. For edits, complete
  the header and verification checks in `AGENTS.md`.
