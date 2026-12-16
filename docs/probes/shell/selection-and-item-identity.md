# Selecting items in Explorer's native view

Behaviour of DefView's selection APIs found by private ExplorerBrowser probes
(Windows 11 26100). The mod mirrors its selection into the hidden native view,
so each of these shaped a rule in the code.

## Select all

- `OLECMDID_SELECTALL` returns `OLECMDERR_E_NOTSUPPORTED`; a null Shell item
  and folder index -1 are rejected.
- `IShellFolderView::Select(SFVS_SELECT_ALLITEMS)` works, and
  `ItemCount(SVGIO_SELECTION)` then reports every item. Use it, with a queried
  OLE command target as the alternate. Never infer success from the mod's own
  flags; import the native selection afterwards.

## Enumeration differs from the view's catalog

- Desktop: the folder enumerated 35 children, the view held 34. Two children
  shared the Control Panel caption with different PIDLs. `GetSelectionState`
  returned `ERROR_NOT_FOUND` for the extra one, yet `SelectAndPositionItems`
  returned `S_OK` and left the old selection. Enumeration flags, attribute
  checks and `SHGetRealIDL` did not reconcile them.
- Rule: provider-backed folders take their child PIDLs from
  `IFolderView::Items(SVGIO_ALLVIEW)` (non-agile: copy on the owner STA in
  bounded slices). `S_OK` from `SelectAndPositionItems` proves nothing; check
  membership.

## Folders that cannot compare IDs

- A server's share list (`\\server`) answers `CompareIDs` with `E_NOTIMPL`.
  DefView then finds no item by ID: `SelectAndPositionItems` returns `S_OK`
  and selects nothing; `GetSelectionState` fails. Such folders are selected by
  view index instead (fixed in 1.1.40).

## Items the view has not taken yet (issue #56, SSHFS)

- `IShellFolderView::AddObject` stores the item at once (count 1 -> 2), but
  `IFolderView2::GetSelectionState` rejects it with `E_INVALIDARG` until the
  list takes it from the view's own queue, even for the view's own PIDL.
- `DISPID_CONTENTSCHANGED` does not fire for it, and a message posted right
  after `AddObject` arrives too early. The working fix asks the view to
  re-list (`IShellView::Refresh`) and reapplies the selection on
  `DISPID_FILELISTENUMDONE`.

## The hidden view never paints

- The command bar leaves its start-up button set only on the view's
  `DISPID_VIEWPAINTDONE` (`CDefView::_FireEvent(211)` to
  `CommandBarViewAdapter::Invoke`). A hidden native view never paints, so the
  mod raises that event after its own first frame (fixed in 1.2.2). The view
  hands out its automation object only as `IDispatch`; query it for
  connection points.
