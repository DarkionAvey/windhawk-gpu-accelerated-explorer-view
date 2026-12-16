# New items and their rename (1.1.23, final design)

## Where New creates

Convention (KDE Dolphin): the shortcut, command bar and background menu
create in the open folder; New in one folder's own menu creates inside that
folder (also for folders inside expanded folders); a file's menu has no New.

How Windows 11 decides (from live probes, build 26300):

- The Shell's New menu (`CLSID_NewMenu`) creates in the folder given to
  `IShellExtInit::Initialize`; the view's `GetFolder` is never asked.
- Windows 11's menu runs New as its own command (`CNewItemCommand`,
  IExplorerCommand), not through the HMENU it was given, often on another
  thread. `CNewItemSubCommand::Invoke(items)` receives the clicked folder,
  then `CreateAndInitializeNewMenu` -> `CNewMenu::Initialize` is given the
  window's folder. That call is the decision point.
- `CNewItemCommand::GetState` is asked only for the background menu.

Implementation (`InstallFolderNewMenu`, all hooks or none):

- `CDefView::_DoContextMenuPopup`: a one-folder item menu (file-system
  folder, not a zip, without its own `NewFolder`) gains the Shell's New
  submenu for that folder (`FolderNewMenu`). The folder comes from the mod's
  selection for nested rows, else the menu's `IObjectWithSelection`.
  Windows 11's menu then shows its own New command.
- `CNewItemSubCommand::Invoke` + `CNewMenu::Initialize`: within one Invoke on
  its thread (`t_newMenuFolder`), the New menu is initialized with the single
  folder it was invoked on. Background New is invoked on the open folder, so
  it is unchanged.

## Rename after creating: one route

Every route that renames a new item in Explorer ends with Explorer asking
its view to select and edit that item: `CDefView::SelectAndEditItem`
(`INewMenuClient::SelectAndEditItem`, flags `NMCSAEI_SELECT|NMCSAEI_EDIT`).
This covers the command bar, Ctrl+Shift+N, the Windows 11 and classic
background menus (mouse or keyboard), a folder's own New, and Send to >
Compressed (zipped) folder. The Windows 10 ribbon is expected to take the
same route but is not yet checked on Windows 10. Routes without a rename in
Explorer (New > Shortcut wizard, paste, drag, extract) never call it.

The earlier design (recording a creation intent per command, keystroke and
menu thread, then matching the Shell's creation report) is removed. It broke
on Ctrl+Shift+N (intent recorded twice per keystroke) and on Windows 11's
menu (New runs on another thread).

Flow:

1. `DefViewSelectAndEditHook` records the item's path for the view's tab
   (`expectedEditPath`, with the navigation token).
2. `AcceptExpectedEdit` turns it into the pending created item once it
   exists: at once if already listed or on disk, else on the Shell's
   creation report for that exact path.
3. `TryStartCreatedItemRename` opens the GPU rename on its row. Inside a
   folder of the view, the row comes from that folder's listing: a collapsed
   folder is expanded; an expanded one already listed without the item is
   listed once more (`pendingCreatedItemRefreshQueued`), because the Shell
   sent no creation report for Send to > zip inside an expanded folder.
   `ReceiveInlineTreeResults` retries. Any other parent (the open folder,
   a drive root, a library's save location) waits for the open folder's
   listing. A newer request replaces an item still waiting for its row.
4. Explorer's own label editor, if it still appears, is adopted
   (`AdoptNativeRenameEditor`).
5. A click, wheel or key (other than the New shortcut itself) before the
   rename opens cancels it.

## Renaming an expanded folder

A renamed folder's rows and its descendants' are the same rows under the new
path (`inlineRowRenames`), so the folder stays expanded under its new name.
When rows are rebuilt or a folder is listed again, nested rows are matched by
path after renames; only rows that really appeared or left animate.

## Behavior changes

- Explorer's normal item menu for one folder gains New wherever Explorer's
  view is used in this process: open folders, drive roots, the desktop.
- In views without expandable folders (grid, List, option off), New on a
  folder creates inside it without a rename field; the row is not shown.

## Logging

With logging on: `EDIT_EXPECTED` (Explorer asked to rename an item),
`CREATED_DROPPED` (why a pending rename was abandoned), `CREATED_EDIT_OPEN`
and `NATIVE_EDIT_HANDOFF`.

## Open

- Changes inside expanded folders that are not made through the Shell may
  not be reported (Send to > zip was one). See the follow-up on giving each
  expanded folder its own file-system watch.

## Correction (1.2.2): availability and item list

Windows 11's menu also asks `IsIDListFolderTargetReadOnly` and
`CEnumNewItemSubCommands::s_CreateInstance` about the tab's open folder while a
folder's item menu is open (log of 2026-12-14: right-click on Desktop, both
asked with `C:\`). From This PC, New was greyed out; from a drive's root it had
only Folder. 1.1.39 answered both only for the Miller column in use.
`NewTargetFolder` now answers with the right-clicked folder while its menu is
open (`t_folderItemMenu`), in every view; the command bar is not affected.
