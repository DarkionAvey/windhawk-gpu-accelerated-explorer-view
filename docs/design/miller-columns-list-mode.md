# Miller columns in List mode (drafted at 1.1.24)

Plan of record: `docs/design/inline-folder-trees-plan.md` (Finder reference, chain
root, scroll bars, decisions). Where it conflicts with `latest.cpp` (1.1.23),
`latest.cpp` wins: it carries the expandable-folder machinery, its tests and
Dolphin's conventions.

## Owner decisions (1.1.24)

1. **The native view stays bound to the root (first) column**, as with
   expandable folders. Every other column is detached and acts through the
   existing inline machinery: selection bridge, Windows 11 menu through
   `CDefView::_GetItems`, rename (single, sets, cross-folder), New, delete,
   drop, clipboard, status bar. No navigation per focus move, so nothing
   reaches Back/Forward (the 1.1.20 spike showed `SBSP_WRITENOHISTORY` can't
   keep column moves out of history). Address bar, title and Back/Forward
   show the root folder. This replaces the plan's "focused column is the
   native view".
2. **Scope:** phases 2 and 3, plus anything from phases 4-6 that can be
   adapted from the inline machinery (context menus, drag and drop onto
   folders in any column, spring-loaded folders through the drop code). Novel
   work outside phases 2-3 is deferred: the preview column hosting
   `IPreviewHandler`, UIA providers for detached columns.

## Core idea: the inline model, projected horizontally

The expandable-folder model already holds everything a column strip needs:
one flat `entries` vector, root rows (`treeDepth == 0`) from the native view,
grafted child rows (`treeDepth == d`) from `InlineTreeNode` listings on the
tab's own lanes, one `selectedFlags`, and all the Shell plumbing for rows
outside the native folder. Miller columns are a second **projection** of the
same model:

| | Expandable folders (Details) | Miller columns (List) |
|---|---|---|
| Open nodes | Any set | One path: at most one open folder per depth |
| Row of depth d | Under its folder, indented | In column d |
| Vertical position | Global document order | Its index within its column |
| Vertical scroll | One for the list | One per column |
| Horizontal scroll | Details columns (`horizontalScroll`) | The strip (same state) |
| Opening a folder | Arrow, Right | Selecting it (click, arrows), as Finder |

Because rows keep their flat indices, every function that works on
`entries`/`selectedFlags` (selection sync, `InlineSelectionDetached`, the
bridge, rename, commands, drop targets, type search per column) is reused
unchanged. Only geometry, hit testing, scrolling and the path rule are new.

## Mapping onto latest.cpp

- **Mode switch:** `MillerLayout(state)` = option on, List mode
  (`!gridView && !columnsView && layoutNativeMode == FVM_LIST`), not This PC.
  `InlineTreeLayout` stays Details-only; shared helpers that mean "the inline
  model is active" (`InlineTreeActive`, grafting, change notes, selection
  detachment) accept either layout through one predicate.
- **Path rule:** opening a folder at depth d closes every node at depth >= d
  that isn't its ancestor (existing `CancelInlineTreeNode`/node removal), then
  requests it (`RequestInlineTreeNode`). Driven by the focused row: a
  single-selected folder opens its child column; a file or a multiple
  selection closes columns to its right (Finder). Settled via the existing
  posted path, never inside a selection commit.
- **Geometry** (one place, used by paint, hit testing, motion and tips):
  - column x: sum of column widths before d minus the strip scroll
    (`horizontalScroll`), mirrored in RTL;
  - row y within a column: (index - column's first row) * `rowPx` minus that
    column's vertical scroll;
  - `DocumentRowTop/Left`, `LayoutRowMotionVisual`, `VisibleItemRows`,
    `RowFromPoint`, `EnsureVisible`, `ClampScroll` get a Miller branch;
    `itemWidth` becomes the column's width for its rows.
- **Per-column state:** vertical scroll (now/target, for the existing scroll
  animation), width (default: Explorer's DPI-scaled List column width; user
  dragged widths kept per column index for the tab).
- **Scrolling:** wheel over a column scrolls that column; Shift+wheel and
  horizontal wheel/touchpad scroll the strip (existing horizontal scrollbar,
  theming, auto-hide); bringing the focused column into view uses the
  existing horizontal animation.
- **Keyboard (Finder):** Up/Down within the column; Right enters the open
  child column (selects its first item); Left returns to the parent column
  (keeps the folder selected, closes columns to its right); Left in the
  first column = Alt+Up (navigate the native view to the parent, prepend);
  type-to-select within the focused column; Home/End/PageUp/PageDown within
  the column.
- **Mouse:** click selects (and opens a folder's column); Ctrl/Shift ranges
  only within one column (Finder); marquee within the column under the press;
  double-click opens through the existing inline/native open paths.
- **Resizing:** a grip at each column's trailing edge, drag resizes that
  column; the strip width follows.
- **Root and going up:** Up (Alt+Up / the Up button / Left in the first
  column) navigates the native view to the parent as Explorer does; the old
  root folder becomes the selected item of the new first column and its open
  path is restored through the existing Back/Up return path
  (`inlineTreeReturnPath`). External launches (`SHOpenFolderAndSelectItems`)
  start at the native folder.
- **Grouping:** columns are never grouped (as expanded children are not).
- **Native-host suppression, fallback and unload:** unchanged (one overlay,
  one native view).

## Deferred

- Preview column with the real preview handler; Explorer's own preview pane
  already follows only the root column's native selection.
- UIA providers for detached columns (Narrator sees the root column).

## Option

`Column view in List mode` (boolean, off by default), with `OptionCatalog`,
effect assertion and `kCoverage` entries. With it off, List output is
unchanged.

## Draft status (first pass)

Done: option and predicates, strip model (`RebuildMillerColumns`,
`FitMillerColumns`), geometry, hit testing, `EnsureVisible`/`ClampScroll`,
path from selection through the posted selection notice
(`UpdateMillerPath`, Miller-owned folders closed when the path leaves them),
`StartMillerPath` on entering List, keyboard (Left/Right between columns,
Up/Down/Home/End/Page in a column, Shift ranges in one column), wheel per
column, Shift/horizontal wheel for the strip (strip width is the horizontal
extent), trailing chevrons and spinners.

Widths (owner decision): names are never measured. Columns before the last
have one fixed width (row leading content + `kMillerColumnTextDigits` digits
+ chevron, following text size and zoom); the last fills the free space
until that is below the fixed width, then everything is fixed and the strip
scrolls. Refitted in `ClampScroll`, so resizes and zoom follow.

Deferred by the owner: per-column grouping (each column a contained view
using its own folder's grouping, independent collapse); resize handle and
double-click-to-fit.

Not yet: per-column vertical bars and the strip's
horizontal bar (both gated on Details' `ColumnsPresented`), smooth per-column
scroll animation (columns jump), inactive highlight on path folders, Up
restoring the old root as the selected folder of the first column, rows left
selected in columns that close when entering List.
