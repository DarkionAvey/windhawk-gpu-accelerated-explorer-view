# 1.1.26 – invalid handles in native-multiple-rename under handle tracing

With `GPU_OVERLAY_HANDLE_TRACE` set, Windows raises `STATUS_INVALID_HANDLE`
(0xC0000008) for every use of a closed handle. `native-multiple-rename` then
crashed in its private-desktop child. Without tracing it passes. Two sources:

## Test helper (fixed)

`ProcessHandlesUnder` probes handle values from a system handle snapshot with
`GetFileType`. Shell threads can close a value between the snapshot and the
probe. The probe now runs under a vectored handler scoped to that thread and
that call: a raised stale reference is continued, so the probe just fails, as
it does without tracing.

## Not the mod: a Windows thread-pool wait

The remaining fault is `SetEvent` on a closed handle, called directly by
`ntdll!TppExecuteWaitCallback` on a pool thread, near the end of the test.

- The mod's only wait registration (`DispatchThreadExited`, the dispatch-thread
  exit watch) was instrumented: in the child it never registered and never
  signalled. The test harness installs no `DispatchMessage` hook, so that path
  never runs in tests.
- The trace shows the value was closed by its owner long before the bad
  reference and reused by other handles since, so the registering component
  held a stale event handle. Without tracing that `SetEvent` fails quietly or
  signals an unrelated reused handle.
- Windows' handle trace records no stacks on this build, so the component
  could not be named from the trace.

On an invalid-handle crash the harness now prints the trace history of the bad
value (`HANDLE TRACE:` in the test's stderr). Handle tracing stays opt-in;
`native-multiple-rename` cannot run with it until the Windows component is found.
