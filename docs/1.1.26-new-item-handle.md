# 1.1.26 – the directory handle left by new-item-edit-request

`new-item-edit-request` failed at fixture cleanup: a handle on the test's open
folder (access `0x00100081`: list directory, read attributes, synchronize)
stayed open for the whole 60 s wait. It failed on 1.1.24 too, alone and after a
restart; the nested variant never failed.

## Findings

- Windows' handle tracing (enabled in the test process at start; printed at
  cleanup) shows the handle opened in the test process by a thread that has
  exited, with no user-mode stack recorded.
- Not the mod's folder watch: registering it without `SHCNRF_InterruptLevel`
  still failed 4 of 8 runs.
- Not the archives: `.txt` names in place of `.zip` still failed 2 of 8.
- The trigger is the test's `SHCNE_UPDATEDIR` report for the open folder
  (`Live::Flush`) in its last step: without it, 0 of 8 failed. The nested
  variant refreshes `alpha` instead and never failed.
- The mod's report handler does nothing for a refresh of a plain open folder
  with nothing expanded. Explorer's view (DefView) handles it without a full
  listing (no `DISPID_FILELISTENUMDONE` follows) and, when the view is closed
  right after, keeps a directory handle on that folder.

## Change

The step waits for the item's own creation report to be received (it is
delivered synchronously, `SHCNF_FLUSH`) instead of sending a refresh of the open
folder: 10 of 10 runs pass. The handle trace stays in the test harness (set
`GPU_OVERLAY_HANDLE_TRACE`; tracing makes Windows raise on closes of invalid
handles, so it is off by default) for the
next handle left at cleanup. The test was removed from the flaky list.
