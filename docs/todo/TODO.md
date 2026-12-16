# To do

Open work collected from all earlier handoffs, audits and evaluations up to
1.2.3. Items that were fixed are not listed; their findings, where useful,
are in [../probes](../probes). Logs referred to here are in `logs/` (local,
ignored by git).

Status: **blocked** = needs evidence from the user first; **deferred** = agreed
to do later; **check** = written by an audit, fix not recorded, verify against
the current source before acting.

## Bugs

| Item | Status | Notes |
|---|---|---|
| Stuck Windows 11 popup takes the clicks at the top of the view | blocked | [stuck-winui-popup.md](stuck-winui-popup.md). Needs a log that starts before the right-click, the row type, and whether Explorer does it with the mod off. |
| A Miller column goes blank (comes back after Alt+Tab or a parent change) | blocked | `[GPU miller paint]` diagnostics are in place (last 6 frames per column). Waiting for a log with those lines. No fix before that. |
| `miller-right-drag` fails each time on the dev PC ("later column": the drag does not start) | open | Same failure on 1.2.1, so not caused by 1.2.2. Cause not known. |
| `external-selection-change-target` failed once after a reboot | watch | Passes alone. Needs that run's report folder if it repeats. |
| `library-inline-changes` / `library-miller-changes`: "the Shell's report never arrived [rename]" | watch | Seen in 1.1.29. Needs a capture of the node's registration and the Shell's library notifications. |
| Cross-folder set rename can lose the whole selection under parallel load | watch | [../testing/expanded-folder-parity.md](../testing/expanded-folder-parity.md) gap 2. The test prints `[GPU selection` lines on failure; fix from that log. |
| Undo after a nested rename does not rename back in the test host | open | Same file, "Parity tests still to write". Probe Ctrl+Z on a nested rename in live Explorer. |
| Header column menu applied after a navigation | blocked | Context-menu audit item 15 (1.1.41). Needs a log. |
| Entering C: with Right opened `$GetCurrent` by itself | low | Kept behaviour (Finder: first row selected, a folder opens next). Cause not confirmed: Miller columns always list again, so a cached first row is unlikely. Needs a log if it happens again. |
| Expanded folders under This PC: removable drives and network shares not tested with the new disk watch | open | [../design/file-change-tracking.md](../design/file-change-tracking.md). |

## Robustness

- **Worker failure recovery** (deferred, D3 in 1.2.2):
  [worker-failure-recovery.md](worker-failure-recovery.md).
- **Audit residuals** (check). From the 1.1.40 validation of the 1.1.39 audit,
  theoretical, need a substituted failure to test:
  - `SelectNativeItemsExact`: an empty caret matches a row whose name lookup
    failed; a failed `Item` call skips the replacement after the wrong row was
    deselected.
  - `ExactChild` / `ParseDisplayNameExact`: a failing `ChildParsingName` is
    taken as "no such name", so a case-different PIDL is accepted.
  - `SortForecast::WriteSaved`: without a parsing name, two folders of one
    folder type share one sequencing key.
  - `WriteSavedLocked`: Sort and grouping are written one at a time; a failure
    part way leaves a mix and the request is dropped.
  - `InlineSelectionPidls`: a failed `ILCloneFull` adds a null item and still
    succeeds.
  - `FolderNewMenu`: `InvokeCommand` / `GetCommandString` send every id at or
    above the split to New, with no upper bound.
  - `ForgetMissingInlineNodes` calls `DiskSpellingOf` (disk I/O) on the UI
    thread per unlisted expanded folder: slow on a slow share.
- **Audit residuals from the 1.1.42 audit** (check; not named in the 1.1.42 or
  1.2.x changelog): watch deregistration posted after the last drain; batch
  renames and change bursts multiply UI-thread work; selection queries walk the
  whole folder; navigation hover handoff can restore an obsolete highlight;
  saved column choices are open to partial writes.
- **Context-menu audit, low items** (1.1.41 ranking): 4 (failed clear still
  opens the background menu), 7 (one process-wide New destination record),
  and 26, 28, 9, 5, 10, 11, 12, 13, 24 (source document removed; re-audit the
  menu code if these matter).
- Folder-size "known missing" state and pruning of deleted paths need their
  own representation (1.1.29 evaluation).
- Test-host note: a folder change held back while the rename box is open
  resumes only on Explorer's 250 ms view timer, which the test host does not
  run. A flush-and-settle after Shift+Delete hung teardown because of it.

## Performance (measure first)

- Relisting a child rebuilds the row model on the UI thread; pane refill
  copies and indexes the folder on the STA. Direction: publish immutable rows
  with a ready index from the worker.
- Off-screen Miller columns still request icons. Skipping them needs demand to
  rerun when the strip scrolls a column into view.
- Large-selection fallback runs on the UI thread when bulk selection fails;
  needs a design with continuation.
- Deferred namespace prefix copies: bounded by slow names; measure with the
  `[GPU names]` log before batching.
- Shared D2D device across tabs: about 21 MiB per tab beyond the swap chains.
  Conflicts with tab-owned devices on independent lanes; needs a design.
  Measurements: [../probes/performance/vram-reduction.md](../probes/performance/vram-reduction.md).
