# Explorer's empty-space menu, Sort by / Group by and status bar count (probed at 1.1.29)

Measured on Windows 11 26100 (Explorer 10.0.26100.10068) with
`tools/explorer-call-tracer.wh.cpp`. The mod's Miller-column menu, arrangement
and status-count hooks are built on these findings.

## The probe: `tools/explorer-call-tracer.wh.cpp`

A standalone diagnostic Windhawk mod. Run it alongside any other mod, enable
debug logging, reproduce, save the `[CallTracer]` lines, disable it.

- Hooks every function of the listed modules (default shell32, ExplorerFrame,
  windows.storage) whose qualified name (no return type, parameters or
  template arguments) contains a pattern. Telemetry and smart-pointer plumbing
  (`tip2::`, `wil::`, `WRL::`, `ATL::`, `std::`, `SafeRelease`) is skipped:
  hooking it crashed Explorer (fail-fast 0xC0000409/0xA).
- Functions shorter than 32 bytes, or with `int 29h` in their first bytes, are
  skipped: the hook's patch would overwrite the next function.
- Each hook is a generated pass-through stub (keeps rcx/rdx/r8/r9, xmm0-3)
  that logs the function, its caller and `this`, then jumps to the original.
- Menu patterns log in call order only while Explorer dispatches a right-click,
  the menu key, Shift+F10 or a menu command (`begin`/`end` lines).
- Always-logged patterns log at any time, with their first three arguments;
  property-key arguments are named (`a2key=System.ItemTypeText`) and sort-column
  arrays listed (`sort=[System.DateModified desc, ...]`). Identical consecutive
  calls collapse into a repeat count.
- Symbols come from Windhawk's cache at load; nothing resolves while tracing.
- Windhawk keeps saved settings: after changing the defaults in the source,
  reset the mod's settings or paste the new values.

`tools/explorer-stall-profiler.wh.cpp` is its companion for timing: it samples
the UI thread's stack while a dispatched message runs long.

## Empty-space menu

```
CDefView::WndProc (WM_CONTEXTMENU)
 -> _OnContextMenu -> _DoContextMenu
 -> CItemsView::ShowContextMenu -> UIItemsView::ShowContextMenu
 -> CDefView::OnBackgroundContextMenu   (OnSelectionContextMenu when its list has a selection)
 -> GetGroupBy; DoBackgroundContextMenu
 -> GetItemObject(SVGIO_BACKGROUND)     the folder's background menu (New, Paste, Terminal, handlers)
 -> _InitViewMenu -> _InitArrangeByMenu / _InitGroupByMenu
      reads CViewSettings::GetSortColumns(riid, ppv), GetGroupByProperty, GetFolderFlags;
      the property list from the view's folder (_AddColumnsToMenu -> _CanGroupBy)
 -> _DoContextMenuPopup -> DoCuratedContextMenu -> IContextMenuPresenter (Windows 11 menu)
```

The Windows 11 presenter does not block: `_DoContextMenuPopup` returns at once
and the chosen command arrives later, in a separate message.

The classic menu seen in later Miller columns was the mod's own
(`CreateViewObject` + `TrackPopupMenu`).

## Sort by / Group by commands

All arrive through `CDefView::_InvokeContextMenu` -> `CContextMenuOnHMENU::InvokeCommand`
-> `WM_COMMAND` -> `CDefView::_OnCommand`.

| Click | Id | Path |
|---|---|---|
| Sort by > key | 0x7B02+ | `_ArrangeByCommandId` -> `ArrangeByColumn(0, key)` -> `_ArrangeByMode` -> `_ApplyArrangeBy` |
| Sort by > Ascending / Descending | 0x7B00 / 0x7B01 | `_ApplyArrangeBy` |
| Group by > key | 0x7603+ | `_ArrangeByCommandId` -> `ArrangeByColumn(1, key)` -> `_ArrangeByMode` -> `_ApplyArrangeBy` |
| Group by > Descending | 0x7601 | `_ApplyArrangeBy(.., ascending 0)` |
| Group by > (None) | 0x7602 | `CDefView::SetGroupBy(PKEY_Null, 1)` |

`ARRANGEMENT_TYPE`: 0 sort, 1 group. `_ApplyArrangeBy(ISortColumnArray*,
group key, group ascending, key)` receives the resolved result (the new key
first, Name breaking ties, direction applied to every column) and writes it
with `CViewSettings::SetSortColumns` and `SetGroupByProperty`. Explorer
resolves each command from the current settings it reads back
(`CViewSettings::GetSortColumns` / `GetGroupByProperty`).

## Status bar

`CStatusBarModuleInner::OnContentsChanged` -> `FetchProperties`:
`_GetShellItemArrayView(view, &items, &count)` gives the idle "N items",
`_GetShellItemArraySelected` the selection; both feed
`CreateStatusBarPropertyStore`, formatted by
`CStatusBarPropertyStore::_FormatStatusBarCountAndSize`.

## How the mod uses it (1.1.29)

- A later column's empty-space menu is column 0's own request
  (`OpenColumnNativeMenu`), sent as a keyboard request with the real point
  given back to `OnBackgroundContextMenu`; `OnSelectionContextMenu` is
  redirected to it. `GetItemObject(SVGIO_BACKGROUND)` builds the view's whole
  menu (`_CBackgrndMenu_CreateInstance`: the view's part from
  `_Create_BackgrndHMENU`, the folder's from `IShellFolder::CreateViewObject`).
  While a column's menu is built, only the folder's part is the column
  folder's (`CFSFolder::CreateViewObject` hook). Answering `GetItemObject`
  with the folder's menu alone dropped View, Sort by, Group by, Refresh and
  Paste. A view whose folder is not a file-system folder gets the column
  folder's menu alone.
- While that menu is built or runs one of its commands (recognised by the
  presenter's menu object in `_InvokeContextMenu`), `CViewSettings` reads
  report the column's sort and grouping, so check marks and resolved commands
  are the column's. `_ApplyArrangeBy` and `SetGroupBy` apply the result to the
  column (`ApplyMillerArrangement`) and skip column 0's view.
- The column keeps the chosen order in its tree node (`chosenSort`), and the
  folder's saved view state is written as well.
- `_GetShellItemArrayView` reports the focused column's item count.
- The Sort by / Group by property list still comes from column 0's folder.
