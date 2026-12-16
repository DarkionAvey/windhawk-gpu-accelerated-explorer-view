# Miller columns: New follows column 0 (1.1.39)

## Measured

- A later column's menu is built on column 0's CDefView. The column's folder object goes into the menu (FolderMenuCreateHook).
- The New handler and Windows 11's menu ask the view for its folder (`IFolderView::GetFolder`). Callers: shell32, windows.storage, Windows.UI.FileExplorer, ExplorerFrame, and RPCRT4 for cross-apartment calls.
- The classic menu ("Show more options") shows the column's correct New list. Windows 11's menu shows the command bar's New list, and the command bar's New button shows the same items (column 0's).
- The command bar reads the view's folder after each selection change, inside the mod's SelectionChanged delivery too.

## Kept (1.1.39)

`ColumnMenuViewFolder` (GetFolder hook) gives the menu's column folder while that column's menu is built, shown or runs a command. The New handler takes its target from it, so a new item is made in that column.

## Failed and removed

- Giving the focused column's folder from GetFolder at all times, and re-notifying Explorer on each focus-column change. The New list stayed column 0's: the command bar's New list does not come from GetFolder alone.

## Probe result

`tools/explorer-new-button-trace.wh.cpp` (docs/probes/explorer/command-bar-new-button.md) found the New list built in shell32 from column 0's folder, passed as an argument:

- `CCommonCommandState::GetState` → `_CanNewFolder` → `CanDoNewFolderInFolderFromSite` → `CanDoNewFolderInFolder(IShellItem* folder)`: is New available.
- `CNewItemCommand::EnumSubCommands` → `CEnumNewItemSubCommands::s_CreateInstance(PCIDLIST_ABSOLUTE folder, …)` → `CNewMenu::Initialize(folder)`: the list.

## Failed and removed (second attempt)

Hooking both functions in the mod and passing the folder of the column in use did not change the New list. Not yet known: whether the substitution ran, or whether these functions decide the list. The probe now tests the substitution alone with a fixed folder (setting "Substitute folder").

## Logs of 2026-12-08 (mod hooks on shell32)

- The hooks run and the redirect works when the tab state is current:
  `given=C:\Users column0=C:\Users focus=2 source=focus passed=C:\Users\rog\Desktop`.
- Explorer asks about New only when the native view changes or raises
  SelectionChanged. A change of the Miller focus column did neither, so
  Explorer kept the answer it got for column 0 (the list was asked once).
- When column 0 navigates, Explorer asks before the tab binds the new view
  (`same=0`). Passing through is correct then: column 0 is the column in use.
- Fix: `QueueInlineSelectionNotice` also fires when the folder of the column
  in use changes (`CommandColumnFolder`), from the Miller focus changes. It
  delivers the existing DShellFolderViewEvents SelectionChanged, so Explorer
  asks again and the hooks answer for the column in use.

## Correction: the re-trigger (probe-confirmed)

- The SelectionChanged notice did not refresh New: the command bar evaluates
  its commands only on navigation (probe call stacks).
- Probe F7 + F9 confirmed that `CommandBarViewAdapter::OnBrowserNavigated`
  on the window's adapter re-evaluates New and updates the button.
- The mod hooks it (Windows.UI.FileExplorer.dll). Each tab on the navigating
  thread (one browser thread per window) keeps the adapter (held identity
  and the called interface). When the folder of the Miller column in use
  changes, `DeliverInlineSelectionNotice` calls `RefreshCommandBar`, which
  calls `OnBrowserNavigated` again. A tab created after the navigation takes
  the record from a sibling tab.
- Behaviour change: the command bar re-evaluates all its commands when the
  column in use changes to a column with another folder.

## Worker-thread record and ID lifetime

- Windows 11's menu reads New again on a thread-pool thread, where no tab can
  be read. `MillerNewFolderFor` on the tab's thread publishes its last answer
  (`PublishMillerNewRecord`: column 0's folder -> the column in use; cleared
  when column 0 is in use). Other threads use it only for that same column 0
  folder (`RecordedMillerNewFolder`, `source=record` in the log).
- Since 1.2.2 one copy of each distinct folder ID is kept for the life of the
  process (not per tab); the history below explains why it must outlive the call.
- Every ID given to shell32 is kept by the tab that gave it
  (`ViewState::newMenuFolders`, `RetainMillerNewFolder`, one per distinct
  folder) and freed with the tab: the mod used to free it when the hook
  returned, and New's item list crashed reading it
  (`NewMenuExtIterator::GetCurrentSource`). The tab keeps it before it is
  published, so the worker-thread record's folder lives as long.
- To verify: the window's command bar may keep its last New list after the
  tab closes, until it evaluates again (next navigation). Close a Miller tab
  with a later column in use, switch tabs, open New in the command bar, and
  unload the mod with New lists open: Explorer must not crash. Verified by
  hand on 2026-12-08: no crash.
- Open: two windows with the same column 0 folder share one record; the last
  window that answered wins on the worker thread.

## Rename of a new item in a later Miller column

Measured with TEMP log lines (removed). The rename field opened in the
column (`renameColumn=3..4`), then `ApplyDirectoryNames` for column 0
(`list=0`) cancelled it about 30 ms later. Column 0 is listed again when an
item is made deeper down if it is This PC, a drive or Users (free space and
folder changes). The relist now cancels only an editor in its own list
(`RenameRow`). It is not related to the classic or modern menu: the timing of
column 0's relist decides it.

An earlier test of this fix seemed to fail: the log still gave the cancel at
the old source line, so Windhawk ran the earlier build.

## Ctrl+Shift+C

Explorer's Copy as path was left to the hidden native list, whose selection
can differ from the GPU selection (Miller columns, inline children). It now
goes through the same paths as Ctrl+C, with the `copyaspath` verb.

The regression `miller-copy-as-path` found one more fault in the first
column. That key goes to the selection menu that the native view gives
(`GetItemObject`). A menu that was not built answers "copyaspath" with
E_INVALIDARG (0x80070057). After `QueryContextMenu` with `CMF_EXTENDEDVERBS`
(as Explorer's Shift menu builds it), the same call copies the path. Now
`InvokeNativeFileKey` and `InvokeShellMenuVerb` build the menu with extended
verbs when Shift is down.

## This PC lost its groups during a column menu

Logs with This PC as the first column showed the same three drive rows with
a new order hash each time: the shown rows had no group, and the new rows
had "Devices and drives". The grouping switched each time a later column's
menu ran a command such as New.

While a column's menu is built or runs a command, `ViewSettingsGetGroupByHook`
and `ViewSettingsGetSortHook` make Explorer's view answer with that column's
grouping and sort, so its Sort by and Group by items are the column's. The
mod's own `ReconcileShellGrouping` (and `ReadShellSort`) read the same view at
that time and gave column 0 the column's arrangement. When the menu closed,
the next read gave it back. Each switch listed This PC again with other rows,
which is the listing that closed the rename box in `latest.cpp`.

`TryReadShellGrouping` and `ReadShellSort` now do not read while
`ColumnMenuActive()`; the values they keep stay until the menu is done.

Tests: `miller-column-menu-keeps-first-arrangement` (no read of the view
while it answers for a column menu; the test process has no shell32 symbol
hooks, so it checks the rule, not the substituted answer) and
`miller-new-rename-first-column-listing` (This PC listed again with other
groups while a later column's box is open). Each fails with its fix reverted.

