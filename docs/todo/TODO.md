# To do

Open work collected from all earlier handoffs, audits and evaluations up to 1.2.3. Items that were fixed are not listed; their findings, where useful, are in [../probes](../probes). Logs referred to here are in `logs/` (local, ignored by git).

Status: **blocked** = needs evidence from the user first; **deferred** = agreed to do later; **check** = written by an audit, fix not recorded, verify against the current source before acting.

## Bugs

| Item | Status | Notes |
| --- | --- | --- |
| Explorer crashed (access violation in the mod) while pasting from a zip, APU at 5 W | open, cause found | [uia-null-array-crash.md](uia-null-array-crash.md). 2026-12-21 18:00, dump `explorer.exe.8484.dmp`, fault at mod+0xb1a48 in `DirectoryWorkerProc`. `ReadVirtualStatusButtons` (1.2.4.cpp:14929) calls `children->get_Length` after `FindAllBuildCache` succeeded with a null array. Fix: null-check `root`, `children` and `child` in that loop; then audit other COM out pointers. |
| Pictures opened from an expanded folder or a later Miller column don't show the folder's other pictures in Photos | deferred | [child-item-open-path.md](child-item-open-path.md). Child rows use two parallel open paths, neither through a folder view. Probe the sibling mechanism first. |
| Miller: Sort by / Group by submenus of a later column list the first column's choices (This PC → Downloads offers only Free space / Total size, none of a folder's usual ones) | open, needs probe | Reported 2026-12-17. Leads (1.2.4 source): a later column's folder menu is Explorer's own, built on **column 0's** `CDefView` (`OpenColumnNativeMenu`, used when `g_columnNativeMenu` is set). The view's `_InitArrangeByMenu` / `_InitGroupByMenu` add the Sort by / Group by items. The mod only swaps what they *read as current* (hooks on `CViewSettings::GetSortColumns` / `GetGroupByProperty`, found in windows.storage.dll on recent builds) and catches the commands (`_ApplyArrangeBy`, `SetGroupBy`). The **list of choices** most likely comes from column 0's own column set (This PC: Free space, Total size), which nothing redirects. The classic fallback (`AddMillerSortMenus`) is not involved: it offers Name, Date modified, Type, Size plus the column's current keys. Probe: call stacks of `_InitGroupByMenu` / `_InitArrangeByMenu` to find where the candidate keys are read (view columns, `IColumnManager`, folder type's defaults), then supply the column folder's keys there, for example from that folder's `IShellFolder2` / folder-type column list. Also check that a choice outside column 0's column set still reaches `_ApplyArrangeBy` with the right key. |
| Stuck Windows 11 popup takes the clicks at the top of the view | blocked, not reproducible  | [stuck-winui-popup.md](stuck-winui-popup.md). Needs a log that starts before the right-click, the row type, and whether Explorer does it with the mod off. |
| A Miller column goes blank (comes back after Alt+Tab or a parent change) | blocked, not reproducible  | `[GPU miller paint]` diagnostics are in place (last 6 frames per column). Waiting for a log with those lines. No fix before that. |
| Expanding an inline folder above a section header redraws that section's zebra stripes instead of sliding them with the rows | open | Reported 2026-12-22. Check how the stripe phase of grouped rows follows the row motion when rows are inserted above a header. |
| After pasting files out of a zip file, the selection lands on another item instead of the pasted file | open | Reported 2026-12-22. Not reproduced. The Undo selection fix of 23 Dec ([../probes/performance/throttled-cpu-suite-run.md](../probes/performance/throttled-cpu-suite-run.md), inline-dirs-live-parity-undo) covers a selected item that left the list, not a new one, so it may not cover this. Needs a log of the paste. |
| Touchpad back-gesture bubble jumps and keeps re-smoothing while the fingers move, which makes the gesture unusable (touch screen is fine) | open, needs log | Reported 2026-12-22. Code read (1.2.4), no device run yet. **Shared path:** touch and touchpad both feed `ApplyManipulationPan` → `RetargetSwipeFeedback`, which re-aims the bubble's springs on every pan sample (sampling the current pose first, so a retarget alone does not jump). **Touchpad-only differences:** (1) samples come from DirectManipulation (`OnContentUpdated`, cumulative transform minus the last one), pumped once per frame by `Update(nullptr)` in `kMsgFrame` (`MANUALUPDATE`); (2) the bubble's Y follows the accumulated vertical drift (`swipeFeedbackDrag.y`), while touch pins it to the contact; (3) `OnViewportStatusChanged` maps RUNNING → INERTIA to "finger up" (status 2) and INERTIA → RUNNING to a new gesture (status 0 then 1). Status 1 calls `ClearSwipeFeedback` and starts the bubble from its initial pose. **Leading hypothesis:** if DirectManipulation reports INERTIA/RUNNING flips while the fingers are still down, or each short swipe is a new contact, every flip restarts the bubble (matches "restarting every swipe"). Second: per-frame bursts of DM samples retarget the springs in steps. **Needed:** a log with "Log verbosity" on during one slow and one fast two-finger swipe; `[GPU input] SWIPE_RELEASE` lines show each release. Diagnostics added in 1.2.4 (`[GPU touchpad]` lines): every DirectManipulation status transition, every gesture begin/release/end the view receives, and each bubble update (pan delta, edge distance, drag, threshold). |
| Starting a pinch, or a Ctrl+wheel zoom in Miller columns, while rows slide: they jump to their places | open, low | In Details they keep sliding (1.2.4, `BeginAnimatedZoom`). Miller columns and pinching still end the motion at once. |
| Expanded folders under This PC: removable drives and network shares not tested with the new disk watch | open | [../design/file-change-tracking.md](../design/file-change-tracking.md). |

| Items below This PC inside the user's profile (Documents, Downloads, AppData): the Shell sends the This PC view no report of their changes | open, effect not measured | Found 2026-12-23. Names are safe, the mod's own disk watch sees them (`this-pc-expanded-changes`). Icon and column value updates that come only as a Shell report (`SHCNE_UPDATEITEM`) may be missed there; `WatchDirectory` relies on the This PC registration for them. Test one such update in an expanded profile folder. |

## Won't fix

- **Ctrl+V does nothing when another program holds the clipboard at that moment** (decided 2026-12-23). Won't be fixed unless more evidence of destructive behavior is found. Clipboard readers (Windows' clipboard history, KDE Connect, Explorer, the mod itself) open the clipboard right after a Copy; Windows' own Paste command then fails with `CLIPBRD_E_CANT_OPEN` and nothing is pasted. Plain Explorer most likely loses it too (not tested). The mod adds one rare case: a Copy and Paste pressed while it still looks up items in an expanded folder run back to back. Seen only in tests at 5 W: `inline-dirs-live-paste-waits-for-copy` fails about 4 in 10 there. A tested retry is kept for reference in `logs/paste-busy-clipboard.patch` (local; `git apply --ignore-whitespace`).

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

## Tests to write

- **View-mode morph sweep** (requested 2026-12-22): like the sweep tests, but the user changes the view mode (Details, List, Tiles, Content, the icon sizes, Miller columns) while other programs make, save, rename, delete and restore files. Follow every item frame by frame through the morph (cell, icon and name): none jumps, vanishes or appears in the middle of the view, also when the mode changes again before the morph ends or a listing lands during it; at rest, the list matches the folder. Reuse `ViewportLayout::Frames`, `Actors` and the `scroll-sweep` structure; `Frames` does not judge an item's size or icon and name places yet.

## Performance (measure first)

- Relisting a child rebuilds the row model on the UI thread; pane refill copies and indexes the folder on the STA. Direction: publish immutable rows with a ready index from the worker.
- Off-screen Miller columns still request icons. Skipping them needs demand to rerun when the strip scrolls a column into view.
- Large-selection fallback runs on the UI thread when bulk selection fails; needs a design with continuation.
- Deferred namespace prefix copies: bounded by slow names; measure with the `[GPU names]` log before batching.
- Shared D2D device across tabs: about 21 MiB per tab beyond the swap chains. Conflicts with tab-owned devices on independent lanes; needs a design. Measurements: [../probes/performance/vram-reduction.md](../probes/performance/vram-reduction.md).
