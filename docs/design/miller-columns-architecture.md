# Miller columns on latest.cpp (drafted at 1.1.29)

## Owner review of the first draft: rejected approach

The first draft projected one list (the tab's flat rows) into columns, with a
Miller branch in each geometry function. That cannot give a column what a
list has: its own grouping, sort, zebra, marquee, Ctrl+A, scroll bar, row
motion and selection fades all live once per ViewState. Owner direction:
each column is its own list entity; everything a list does, a column does.

Replacement plan (list panes):
- `ListPane`: every per-list field of ViewState (FolderModel rows, sections,
  sort/grouping, selection flags, caret/anchor, scroll and its animation,
  hover, zebra bands, row/group motion, marquee, type search, scroll bar
  state), declared once through an X-macro.
- Column 0 is the tab's own pane (the native binding); column d's pane is
  fed by its inline node's listing (same lanes, same grafting source).
- `BoundPane` swaps a pane's fields into the ViewState for the duration of a
  call (O(1) vector swaps). Paint binds each column and runs the existing
  List body pass inside the column's clip and x offset; input binds the
  column under the pointer (or the focused column for keys) and runs the
  existing handlers unchanged. Presentation copies carry the panes.
- Selection in a column > 0 goes through the existing detached inline path
  (Shell objects of that folder); Ctrl+A, marquee, sort and grouping (read
  and written through the folder's view-state bag) act on the bound pane.
- Columns enter and leave through ColumnMotion (as now); the strip uses the
  horizontal scroll bar and horizontal pans.

Stage 2 work plan (projection hunks reverted; backup of the rejected draft is
in the session scratchpad as projection-draft-1.1.29.cpp):
1. Model: Miller grafts no inline rows into column 0 (`GraftInlineTree`);
   `RebuildMillerPanes` fills pane d from node path[d-1]'s children (keeps
   selection/caret by path, scroll), then runs the List section rebuild bound.
   `millerPathRow` (a per-list field) marks the row whose column is open; it
   paints as selected through `SelectionStrength`.
2. Geometry: `ViewClientRect` returns the bound column's local rect (column 0
   when nothing is bound in Miller); `MillerColumnOriginX` gives its client x.
   `FullClientRect` serves the strip (fit, strip scroll bar, background).
3. Paint: the per-list part of `Paint` runs once per column under a binding,
   a translation to the column's x and a clip to the column.
4. Presentation: the capture of list parts runs per pane into nested models;
   the lane keeps its own panes and applies them bound.
5. Input: mouse messages bind the column under the pointer (the pressed
   column keeps the binding until release) with x made column-local; keys
   bind the focused column (`miller.focus`).

Binding rules (stage 2 as built):
- `OverlayProc` is a router in front of the List window procedure
  (`OverlayListProc`). Pointer messages bind the column under the pointer
  (`miller.pressColumn` holds it from press to the last button up), with x
  made column-local; keys, keyboard menus and type search bind
  `miller.focus`. Ctrl+wheel (zoom) and Shift/horizontal wheel (strip pan)
  stay unbound. A selection the message changed then calls
  `MillerSelectionChanged` unbound.
- `ColumnBinding(state, column, rebind)`: nested bindings are no-ops unless
  `rebind` asks for another column, which sets the outer one aside. Rename
  fields, the drop target, native-selection import (always column 0) and
  drop autoscroll rebind their own column.
- `StripScope` sets every binding aside: paint, frame advance, presentation
  capture/submit, strip rebuilds and non-input messages nested in a bound
  call run unbound. Panes a rebuild drops while bound are retired until the
  last binding ends.
- Screen mapping goes through `ScreenToList`/`ListToClient` (column origin),
  so menus, tooltips and the rename field land on their column.
- Explorer's selection readers (bridge hooks, Delete/Copy/Cut keys, Alt+Enter,
  the posted inline rename) bind the focused column. A column past the first
  never syncs the native view (`SyncNativeSelection` only posts the bridge
  notice); column 0 keeps the native selection. Paste in a column past the
  first is its folder's own (see stages 3 and 4).
- Touchpad/touch pans (DirectManipulation, unbound): vertical scrolls
  `miller.panColumn` (under the contact at gesture start); horizontal pans
  the strip, and only the excess past its ends becomes a history swipe.
- The chevron's band (trailing end, row height) shows/hides the folder as
  the next column (`ToggleFolderPresentation`). Explorer's single-click
  open on a folder row selects it, which shows it as a column.
- A column added past the strip slides in across. A replaced column (a
  sibling folder chosen) slides along the column, up when the new folder
  sits below the old one in the parent list, down otherwise; the old one
  leaves the opposite way (`ColumnMotion::fromOffsetY`/`toOffsetY`).
- Left/Right (mirrored in RTL) move between columns (`MillerArrow`); a
  single folder Explorer selects in column 0 opens as the next column.

Built fresh on 1.1.28. `drafts/1.1.25-miller-draft.cpp` was a reference only.

## Owner decisions

- Column width: one font-derived width (List row leading content plus
  `kMillerColumnTextDigits` digits plus the chevron), following DPI, text size
  and zoom; the last column fills the free space.
- Selecting a file shows no preview column (needs a UX assessment first).
- Left in the first column does nothing; going up stays Alt+Up / Backspace
  (Explorer's own), so arrows never add history entries.

## Model

The inline-dirs state (`inlineTree`, scopes, memory, return path) is the one
source of truth. `MillerLayout` (option on, List, This PC included) presents it as
columns; `InlineTreeLayout` as indented rows. `InlineTreeActive` covers both,
so grafting, listing lanes, change reports, detached selection, menus,
rename, drop and clipboard are shared. Details-only behavior (arrows,
indentation, branch lines, tree Left/Right) checks `InlineTreeLayout`.

- `MillerStrip::path` holds node scopes; `SetMillerPath` expands a missing
  node through `ToggleInlineFolder` (marked owned) and closes owned nodes the
  path leaves (`CloseInlineTreeScope`, shared with the collapse toggle).
- `RebuildMillerColumns` (from `RebuildGroupSections`, which every row-set
  change passes) maps rows to columns in one pass over tree order. The map is
  immutable and shared (`MillerStrip::map`), so presentation copies do not
  copy per-row vectors.
- Entering List: `StartMillerPath` builds the path from the caret's scope
  (`MillerOwnerChain`), else the last expanded scope. Leaving: the strip is
  dropped and nodes (including owned ones) stay expanded in Details.
- Selection drives the path through the posted inline selection notice.

## Geometry and input

The shared entry points branch once: `DocumentRowTop` (slot), `DocumentRowLeft`
(column x with motion), `DisplayRowHeight` (0 off the path),
`VisibleItemRows`, `LayoutRowMotionVisual` (`RowScroll`, `RowItemWidth`),
`LayoutItem` (row moved into its column), `SelectionRect` (contained in the
column), `RowFromPoint`, `EnsureVisible`/`CenterRow`, `ClampScroll`.
`MoveScroll`/`SetScrollImmediate` route to the column under the pointer
(`RouteMillerScroll`), so wheel, touchpad, scroll bar and Page keys scroll a
column. Shift+wheel and horizontal wheel scroll the strip.

Hover and keyboard-highlight motion rest on their row in Miller (no single
row space spans columns).

## Animation

Columns enter with `ColumnMotion::Entering` / `ColumnMotion::At`, the same
helpers Details uses for added metadata columns (factored out of
`StartColumnTransition`/`AdvanceColumnTransition`), on the same clock and
easing. The strip reveals a new column through `AnimateHorizontalTrackTo`.

## Path highlight

`SelectionStrength` treats path rows as selected, so they paint through the
normal selection pipeline. They are not in `selectedFlags`; commands act on
the real selection only.

## Sort per folder

Miller nodes request with `InlineTreeJob::ownSort`: the lane resolves the
folder's order through `SortForecast::Predict` (saved bag, learned type
order, type default) and returns it (`InlineTreeResult::ownSort`).
`PrepareInlineTreeForFolder` re-orders nodes (layout lane, no disk) when the
presentation changes.

## Stages 3 and 4 (as built)

- Grouping: an ownSort job also takes the folder's saved grouping
  (`SortForecast::Predict`) and, after the order, `ResolveDirectoryGroups`
  on the lane (`InlineTreeJob::grouping`, `InlineTreeResult::ownGrouping`,
  `InlineTreeNode::grouping`). Provider groupings (type, size, property) defer
  to the layout lane like provider sorts. `FillMillerPane` applies it once the
  order is final (a provisional order has no group keys), and also refills
  when only `orderPending` changed (the final order keeps the request id).
- Ctrl+A in a column past the first selects its own rows; Invert already did.
- A column's background menu is its folder's own (`MillerFolderMenu`:
  `IShellFolder::CreateViewObject`), hosted by `TrackShellMenu` (shared with
  the classic item menu). Ctrl+V runs that menu's `paste` verb
  (`InvokeShellMenuVerb`, shared with the item commands). Right-click on a
  column's background clears only that column's selection.
- Strip scroll bar: `MillerStripBar` in the current list's coordinates (a
  bound column's own), so the existing hit test, scrub and hover paths serve
  it; `SetHorizontalScroll`/`AnimateHorizontalTrackTo` run under `StripScope`.
  Painted once after the columns. `HorizontalHeight` reports it, so every
  column's vertical bar and bottom padding leave room.
- Slide-out: columns cut past the strip's new end move to
  `MillerStrip::leaving` with their pane and a reversed entrance motion;
  painted beneath the live columns through a leaving `ColumnBinding` until the
  motion ends; a reopened scope stops leaving.
- Drag autoscroll: near the view's left/right edges the strip scrolls; the
  column under the drag scrolls vertically.

## Stage 5: per-column sort and grouping commands

- A column's background menu leads with Sort by and Group by (shell32's own
  labels: string ids 37460, 37462, 37468, 37470, 4256, the command bar's),
  listing Name, Date modified, Type, Size and the column's current keys by
  their property display names. `TrackShellMenu` takes mod entries above
  `kShellMenuExtraFirst`.
- A choice is written to the folder's view-state bag
  (`SortForecast::WriteSaved`: the `Shell\{folder type}` bag's Sort blob,
  its 16-byte header kept, GroupView, GroupByKey:FMTID/PID,
  GroupByDirection, as observed in saved bags) and the node re-sorts on the
  layout lane, which reads the bag back through `Predict`. Explorer opens the
  folder in the same order later.
- The first column keeps Explorer's own Sort by / Group by (its view).

## Not in this draft

- Explorer's command-bar Paste and Sort commands act on the first column
  (Explorer's view); redirecting them needs hooks whose behavior is not yet
  confirmed. The column's own menu and Ctrl+V cover both.
- The modern (WinUI) menu for a column's background; the classic menu is used.

## Focus and selection (Dolphin's column view)

- One active column (`miller.focus`) takes the keyboard. `ActivateMillerColumn`
  is the only activation path (press, Left/Right, the chevron): the column it
  leaves lets its selection go and keeps its caret, as Dolphin's
  `DolphinColumnWidget::deactivate`; path rows stay marked through
  `SelectionStrength`. Activation never changes columns.
- Columns change only when a folder is triggered in the active column: a click
  on it, a key that leaves it the single selection, Right on the caret's
  folder (opened unless it is already the next column), Enter.
- Right activates the next column with its caret on that column's own open
  folder, else where its caret was, else its first row. Left activates the
  parent with its caret on the open folder. Left in column 0 closes every column
  after it (the strip's first state); the folder keeps caret and selection.
- Explorer's own selection is imported into column 0 only as data. It drives
  the path (Alt+Up's previous folder, a created folder) only while column 0
  is the active column: otherwise its echoes would rebuild the strip from
  column 0.
- A scroll bar press scrolls without activating; a press on an empty column
  does not activate it.

## Explorer following the active column: tried and reverted

A draft navigated Explorer (`BrowseObject`, no history) to the active column
once input was idle, so Explorer's own menus (New, Sort by, Group by, Open in
Terminal) would target that column. It was reverted: Explorer stays on the
strip's first folder (column 0).

Measured with a stack-sampling profiler (`tools/explorer-stall-profiler.wh.cpp`):
each navigation blocks Explorer's UI thread for about 110-250 ms
(DirectUI layout about 29%, new DefView creation about 23%, frame update
about 10%, old DefView teardown about 6%; other installed mods add to it).
Plain Details navigation costs the same, but nothing waits on it there. In
Miller columns the next arrow key queues behind it, so moving across columns
hitched. A rotating test square drawn by the render lane kept turning
smoothly through every stall: frames were not dropped, only input was held.
Routing input around Explorer's thread was judged not worth its cost.

Kept from that draft: window-event and initial-loading hooks now ignore
messages that carry no user input (`CarriesInputSource`) and events that are
not about a window itself.

The menu work for columns past the first continues on the column-0 design.

## Later columns' empty-space menu (Explorer's own)

Probed with `tools/explorer-call-tracer.wh.cpp`; see
`docs/probes/explorer/empty-space-menu-sort-group-status-count.md`. A later column opens column 0's own
Windows 11 menu with the column's folder's background object; its Sort by and
Group by read and apply the column's arrangement. The classic folder menu
remains the fallback when those symbols are missing.
