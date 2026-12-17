# To do

Open work collected from all earlier handoffs, audits and evaluations up to 1.2.3. Items that were fixed are not listed; their findings, where useful, are in [../probes](../probes). Logs referred to here are in `logs/` (local, ignored by git).

Status: **blocked** = needs evidence from the user first; **deferred** = agreed to do later; **check** = written by an audit, fix not recorded, verify against the current source before acting.

## Bugs

| Item | Status | Notes |
| --- | --- | --- |
| Pictures opened from an expanded folder or a later Miller column don't show the folder's other pictures in Photos | deferred | [child-item-open-path.md](child-item-open-path.md). Child rows use two parallel open paths, neither through a folder view. Probe the sibling mechanism first. |
| Miller: Sort by / Group by submenus of a later column list the first column's choices (This PC → Downloads offers only Free space / Total size, none of a folder's usual ones) | open, needs probe | Reported 2026-12-17. Leads (1.2.4 source): a later column's folder menu is Explorer's own, built on **column 0's** `CDefView` (`OpenColumnNativeMenu`, used when `g_columnNativeMenu` is set). The view's `_InitArrangeByMenu` / `_InitGroupByMenu` add the Sort by / Group by items. The mod only swaps what they *read as current* (hooks on `CViewSettings::GetSortColumns` / `GetGroupByProperty`, found in windows.storage.dll on recent builds) and catches the commands (`_ApplyArrangeBy`, `SetGroupBy`). The **list of choices** most likely comes from column 0's own column set (This PC: Free space, Total size), which nothing redirects. The classic fallback (`AddMillerSortMenus`) is not involved: it offers Name, Date modified, Type, Size plus the column's current keys. Probe: call stacks of `_InitGroupByMenu` / `_InitArrangeByMenu` to find where the candidate keys are read (view columns, `IColumnManager`, folder type's defaults), then supply the column folder's keys there, for example from that folder's `IShellFolder2` / folder-type column list. Also check that a choice outside column 0's column set still reaches `_ApplyArrangeBy` with the right key. |
| Stuck Windows 11 popup takes the clicks at the top of the view | blocked, not reproducible  | [stuck-winui-popup.md](stuck-winui-popup.md). Needs a log that starts before the right-click, the row type, and whether Explorer does it with the mod off. |
| A Miller column goes blank (comes back after Alt+Tab or a parent change) | blocked, not reproducible  | `[GPU miller paint]` diagnostics are in place (last 6 frames per column). Waiting for a log with those lines. No fix before that. |
| Undo after a nested rename does not rename back in the test host | open | Same file, "Parity tests still to write". Probe Ctrl+Z on a nested rename in live Explorer. |
| Expanded folders under This PC: removable drives and network shares not tested with the new disk watch | open | [../design/file-change-tracking.md](../design/file-change-tracking.md). |

## Robustness

- **Worker failure recovery** (deferred, D3 in 1.2.2): [worker-failure-recovery.md](worker-failure-recovery.md).
- **Audit residuals** (check). From the 1.1.40 validation of the 1.1.39 audit, theoretical, need a substituted failure to test:
    - `SelectNativeItemsExact`: an empty caret matches a row whose name lookup failed; a failed `Item` call skips the replacement after the wrong row was deselected.
    - `ExactChild` / `ParseDisplayNameExact`: a failing `ChildParsingName` is taken as "no such name", so a case-different PIDL is accepted.
    - `SortForecast::WriteSaved`: without a parsing name, two folders of one folder type share one sequencing key.
    - `WriteSavedLocked`: Sort and grouping are written one at a time; a failure part way leaves a mix and the request is dropped.
    - `InlineSelectionPidls`: a failed `ILCloneFull` adds a null item and still succeeds.
    - `FolderNewMenu`: `InvokeCommand` / `GetCommandString` send every id at or above the split to New, with no upper bound.
    - `ForgetMissingInlineNodes` calls `DiskSpellingOf` (disk I/O) on the UI thread per unlisted expanded folder: slow on a slow share.
- **Audit residuals from the 1.1.42 audit** (check; not named in the 1.1.42 or 1.2.x changelog): watch deregistration posted after the last drain; batch renames and change bursts multiply UI-thread work; selection queries walk the whole folder; navigation hover handoff can restore an obsolete highlight; saved column choices are open to partial writes.
- **Context-menu audit, low items** (1.1.41 ranking): 4 (failed clear still opens the background menu), 7 (one process-wide New destination record), and 26, 28, 9, 5, 10, 11, 12, 13, 24 (source document removed; re-audit the menu code if these matter).
- Folder-size "known missing" state and pruning of deleted paths need their own representation (1.1.29 evaluation).
- Test-host note: a folder change held back while the rename box is open resumes only on Explorer's 250 ms view timer, which the test host does not run. A flush-and-settle after Shift+Delete hung teardown because of it.

## Performance (measure first)

- Relisting a child rebuilds the row model on the UI thread; pane refill copies and indexes the folder on the STA. Direction: publish immutable rows with a ready index from the worker.
- Off-screen Miller columns still request icons. Skipping them needs demand to rerun when the strip scrolls a column into view.
- Large-selection fallback runs on the UI thread when bulk selection fails; needs a design with continuation.
- Deferred namespace prefix copies: bounded by slow names; measure with the `[GPU names]` log before batching.
- Shared D2D device across tabs: about 21 MiB per tab beyond the swap chains. Conflicts with tab-owned devices on independent lanes; needs a design. Measurements: [../probes/performance/vram-reduction.md](../probes/performance/vram-reduction.md).
