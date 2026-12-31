# C_Log: the Custard logger

The first job is to get a trustworthy record of startup even when no window
opens. The second is to show that same record inside the SDL3 window. Keep
those steps separate so Nigel can test the logger on its own.

## Ownership and location

The application owns `C_Log` in `Engine/Source/Core`. The logger uses
Platform for exclusive file creation, batch writes, and direct console
output. The window, host queries and console never call back into C_Log.

Use `Logs` under the absolute engine root supplied by the caller. For this
checkout the destination is `Engine/Logs`.
Create the directory on demand and use a distinct file per run. Generated
logs are local, not source files. Report the actual path and reason if the
file cannot open. Do not claim a file was written when it wasn't.

## What a record contains

A **category** says where an event came from, such as Platform. **Severity**
says how serious it is. **Context** is named data, such as a display ID or
physical core count, kept separately from the human-readable message.
Capture the time, producer thread and, where practical, the original call
site. Check format strings and arguments at compile time. Own any data that
must survive the call, including temporary strings.

| Severity | Debug build | Release and other non-Debug builds |
| --- | --- | --- |
| Fatal, Error | Always enabled | Always enabled |
| Warn, Info | Switchable | Switchable |
| Debug, Trace | Switchable | Compiled out, including argument evaluation |

Filtering must not silence Fatal or Error. A labelled Fatal sample tests
the output, not the termination policy. Required work never belongs inside
an expression that can be compiled out.

## CF-01: enabled does not mean delivered

An enabled event reaches the admission decision. It may still meet a full
queue, a failed writer or an unavailable destination. Acceptance means the
logger owns the record. It does not mean a file write has completed.

One consumer batches file writes and returns blocks for reuse. Producers
share a configurable memory budget, including queued and in-flight storage.
No fixed 32 KiB buffer per thread. Track current and peak memory, queue
depth and high-water mark, accepted records, completed writes, filtering,
losses by severity and reason, and emergency attempts and failures. Read
these counters without logging another message.

Each reusable block holds one record and includes its sequence, severity,
length and link in the charged size. The budget charges all allocated
blocks, including retained ones. The limit rounds down to whole blocks.
The logger also uses two fixed 1 KiB call-local buffers while preparing a
submission and one fixed batch buffer on its consumer. Those buffers,
allocator overhead, logger-wide state, library formatting internals and
thread stacks are outside the block budget. The complete serialized line
before its sequence and newline must fit 1 KiB. Oversized records are
rejected and counted, with no heap overflow queue.

**Admission policy:** reserve configurable outstanding slots for Error
and Fatal. The limit counts both queued and in-flight records, and a
returned block can serve the next submission. Reject lower-priority work
before it consumes the reserve.
When the reserve also fills, count the rejection and attempt minimal direct
Platform output. Never silently evict a record or promise delivery to a
broken destination. Console and file success are separate outcomes.

**Emergency policy:** use static, preallocated stderr messages. A real
Fatal call sets a deadline before submission and waits for its sequence.
The diagnostic uses 75 ms. On rejection, timeout or an unconfirmed write,
make one direct stderr attempt. The deadline bounds the wait on the
consumer condition variable. It cannot interrupt formatting or mutex
acquisition, cancel a blocked OS write, bound stderr I/O, or guarantee
durable storage. Normal flush waits for completed file writes up to the
sequence accepted at entry. Shutdown drains accepted work and joins the
consumer, so it can wait for I/O. A failed batch may have left partial bytes
in the file. Its records count as unconfirmed losses, along with records
still queued when the writer failed.

## Assertions are separate

Assertions belong in Core. Record expression, file, line, function, thread,
timestamp, optional message and a stack trace where supported. Use C_Log
normally. Before it starts or after it fails, use non-recursive emergency
Platform output. Development assertions may compile out. Critical checks
stay active in shipping builds. Keep required side effects and recoverable
runtime failures outside assertions. Debug breaks and termination policy
remain open.

Use common typed errors for operations that can fail. They must work with
no logger or assertions running. Preserve the operation and native error
where available. The caller decides whether to report, recover or stop.

## After the standalone logger passes review

Open the file before attempting the SDL3 window. Window creation is the
first reported startup check. On failure, record the reason and shut down
without waiting for a window. On success, format each startup line once.
Give the main thread owned lines to display and send the same text to the
file consumer. The writer must never call SDL.

Report the actual build system, configuration, compiler and target, then
OS, RAM, CPU model, physical cores and logical processors. The existing
host query does not yet provide the OS version or CPU model. Query them in
a later pass or label them unavailable. Compare the visible lines with the
same run's file. Show the five required severity samples, plus Trace in
Debug only. Use the existing software repaint path, not Direct3D.
