# Inline folder trees: Miller columns and expandable folders (drafted at 1.1.3)

Status: original plan (1.1.3). Both features shipped; where the code differs, the code and the Miller column documents win.

## Goal

One per-tab folder-tree layer with two presentations:
- **Miller columns** (List view): one column per folder along a path.
- **Expandable folders** (Details view, like KDE Dolphin): a folder row's arrow
  expands its contents indented beneath it, with no navigation.

Both use the same models, enumeration, selection and actions, described in
"Shared folder-tree layer" below. The Miller section follows first.

When Explorer is in **List** view and the user turns on a new option, the
overlay shows Finder-style columns: one column per folder along the path. No
new view mode goes into Explorer's menus. With the option off, List view stays
exactly as it is today.

## Reference behaviour: macOS Finder column view

These are the conventions users will expect. Items marked *(verify)* should be
checked on a real Mac before they are implemented.

**Layout**
- Columns run left to right. Each column lists one folder; the column to its
  right shows the contents of the folder selected in it.
- The first column is the folder the window was opened at (for example,
  Documents chosen from the sidebar), not the disk root. Going to the enclosing
  folder (Cmd+Up) adds parent columns on the left and starts the path there.
- Folder rows end with a ">" chevron. File rows have none.
- The selected row in the focused column uses the accent colour. Selected rows
  in other columns (the path) use a muted grey.
- Selecting a file adds a **preview column** at the end: a large thumbnail or
  icon, the name, and metadata (kind, size, created, modified, last opened).
  View Options can turn it off.
- When the columns are wider than the window, the view scrolls sideways and
  keeps the newest or focused column in view.
- Long names are cut short with "…", in the middle of the name *(verify)*.

**Column widths**
- Each divider has a grip at the bottom. Dragging it resizes that column;
  Option+drag resizes all columns.
- Double-clicking the grip sizes the column to its longest name; Option+double-
  click does that for every column.
- Widths persist per window *(verify scope)*.

**Selection and keyboard**
- Up and Down move within a column. Typing a name selects within the focused
  column.
- Right moves into the selected folder and selects its first item. Left goes
  back to the parent column, keeps the folder there selected, and closes the
  columns to its right.
- Cmd+Down (or double-click) opens the item; Cmd+Up goes to the enclosing
  folder; Space opens Quick Look.
- Multiple selection (Shift, Cmd) is limited to one column. With more than one
  item selected there is no child column; the preview shows a count
  *(verify)*.
- Clicking any row in an earlier column makes that column the focused one and
  closes the columns after it.

**Other**
- One sort order applies to every column *(verify how groups appear in
  column view)*.
- Drag and drop works onto folder rows in any column, and spring-loaded
  folders open as columns while dragging.
- Back and Forward step through folders visited *(verify whether every column
  change counts as a history step)*.

## Chain root: external launches and going up from the first column

Applies to Miller columns only. Expandable folders keep the native folder as
the root and are unaffected.

**What other file managers do**
- **Finder:** the first column is the folder the window was opened at, not the
  disk root. Cmd+Up adds the parent column on the left. A reveal
  (`open -R`, "Show in Finder") selects the item in the window *(verify on a
  Mac: does the first column become the enclosing folder, or does the path
  start at the volume or home folder?)*.
- **KDE Dolphin** (new Columns view, 2026): the folder you open is the first
  column. Up, Back and the breadcrumb add its parent in front. The post does
  not say what Left does in the first column.
- **win-finder** (Windows Finder clone, PR #6): a location with no recorded
  root starts at the home folder, or at the drive or UNC share for folders
  outside home, instead of at the folder itself. The recorded root survives
  leaving and re-entering column view.
- **Nautilus:** no native column view (a third-party add-on exists).

**Plan**
1. **Root = the folder Explorer opened at, plus its ancestors on demand.**
   An external launch (Firefox "Show in folder", `explorer /select,`,
   `SHOpenFolderAndSelectItems`, a shortcut) starts the chain at the native
   folder, with the selected item focused in it, as Dolphin and Finder do.
   No prefetching of ancestors (decision 5). Anchoring at home or the drive
   as win-finder does would fill a deep path with columns the user didn't
   ask for and push the focused column off screen.
2. **Selected item from a reveal:** if the reveal selects a folder, don't open
   its child column automatically; it opens when the user moves into it,
   so a reveal looks the same as clicking the item.
3. **Going up from the first column** (Alt+Up, Explorer's Up button, Left
   in the first column): get the parent with `ILRemoveLastID` on a clone of
   the folder's PIDL (or `IShellItem::GetParent`, which follows the Shell's
   own parent for libraries, This PC and shell folders), prepend it as a
   column with the old folder selected, and make it the native view. The
   existing columns stay. Backspace keeps Explorer's meaning (Back).
4. **Left in the first column with no parent** (Desktop root, search
   results): nothing happens, as in a list. Don't wrap or beep.
5. **Visible width:** prepending keeps the focused column in view through
   the existing horizontal scroll path; columns that scroll off the left are
   kept while they are still on the path.
6. **Root is per tab and not saved.** A new window, tab or external launch
   starts at its own folder. Address bar, sidebar and Back/Forward outside
   the chain end it (decision 1) and the destination becomes the new root.
   Back/Forward inside the chain move the focus without rebuilding the
   root.
7. **Duplicate external launches into an open tab** (Explorer reusing a window
   for the same folder): treat it as a new selection in that folder's
   column; keep the chain if the folder is already in it.

**Scroll bars**
- **Reference:** Finder, Qt's `QColumnView` (old Dolphin) and the new Dolphin
  view all use **one horizontal scroll bar for the whole strip** and **one
  vertical scroll bar per column**. There is no fixed number of columns: each
  column has its own width and the strip is as wide as their sum. The strip
  scrolls sideways only when it is wider than the view.
- **Plan:** same model. One horizontal bar under the strip, using the mod's
  existing scroll bar drawing, theming and auto-hide. Each column keeps its
  own vertical offset, bar and momentum, and scrolls independently and
  concurrently with the strip.
- **Wheel routing:** the vertical wheel scrolls the column under the pointer,
  not just the focused one. Shift+wheel and horizontal wheel or touchpad
  scroll the strip. A diagonal touchpad gesture splits into the column's
  vertical scroll and the strip's horizontal scroll.
- **Auto-scroll:** moving focus, prepending a parent or opening a child brings
  the focused column fully into view with the existing scroll animation. With
  room to spare the strip stays at its start (left in LTR, right in RTL).
- **Resizing a column** or the window updates the strip width from the actual
  column widths; nothing assumes a fixed count or width.
- **Ctrl+wheel zoom** rescales column widths and keeps the focused column
  anchored.

**Preview column and Explorer's preview pane**
- **When Finder shows it:** only in column view, only while exactly one *file*
  is selected in the focused column, and only with "Show Preview Column"
  on in View Options. A selected folder opens a child column instead; nothing
  selected shows nothing. With several items selected there is no preview
  *(verify on current macOS: none, or a count)*. Newer macOS also has a
  separate Preview pane (Shift+Cmd+P) that works in every view; in column
  view the two do the same job.
- **Explorer already does most of this.** The focused column is the native
  view, so Explorer's own preview pane (Alt+P) and details pane follow its
  selection with no extra work, and they use the real preview handlers
  (`IPreviewHandler`), which the mod can't match. So:
  - Native pane visible: draw no preview column. The pane is the preview.
  - Native pane hidden and `Show preview column` on: draw the mod's
    preview column (thumbnail from the existing pipeline, name, and a few
    properties with property-system display names), only while exactly one
    file is selected, as in Finder.
  - Never show both.
- **Can the mod show or hide the native pane?** Yes, with caveats; confirm in
  the spike:
  - *Read state:* the pane's visibility is Explorer's global setting. Read it
    when the tab opens and on each layout change Explorer broadcasts. Don't
    poll, and don't rely on a window class name without checking it on 26300.
  - *Show or hide:* run Explorer's own toggle command (the same one the
    toolbar and Alt+P use) through the browser, so Explorer updates its
    layout and saves the state itself. Don't write the registry value
    directly; Explorer reads it only when a window opens.
  - *Per folder:* `IExplorerPaneVisibility` (`EP_PreviewPane`) is the
    supported way for a folder to ask for the pane on or off. Explorer queries
    it through the view's site on navigation. It's a request, not a switch,
    and the user's toggle still wins.
- **Default: the mod does not toggle the pane.** It's a global user setting,
  and changing it in one tab changes every Explorer window. At most, add an
  opt-in option later. Changing it on the user's behalf would conflict with
  their choice.
- Resizing the pane resizes the column view, through the existing
  layout-change path.

**Dynamic preview (owner idea): when the user has the pane on, let the mod
manage it.**
- **Finder's preview column is dynamic.** It's the last column of the strip.
  It appears when one file is selected and goes away when a folder is
  selected (that folder's child column takes its place) or nothing is
  selected. It scrolls with the strip like any column, so it never takes
  space from the window.
- **Copying that with the native pane would mean:** hide the pane while the
  selection is a folder, several items or nothing; show it when a single file
  is selected; the strip takes the space back.
- **Risks the spike must clear first:**
  1. *Scope:* the toggle must affect only this window. If Explorer saves it
     globally, every window and the next launch inherit the mod's last
     toggle. If it can't be made window-local, the mod must put the user's
     setting back on fallback, unload and window close.
  2. *Reflow churn:* arrowing through mixed files and folders would toggle
     the pane on every step and re-lay out the whole window (view, pane,
     splitter). Finder avoids this because its preview is just a column. The
     mod's layout path would have to absorb each toggle in one frame with no
     visible blink, which the native pane's own layout doesn't promise.
  3. *Preview handler cost:* each show restarts the pane's out-of-process
     preview handler for the file, so it can be slower than leaving the pane
     open.
- **Recommended alternative: a Finder-style column, hosting the real preview
  handler.** When the pane is on and column mode is active, the mod hides
  Explorer's pane once for this window and draws the preview *as the last
  column of the strip*. It hosts the file's `IPreviewHandler` (the same COM
  handler Explorer's pane uses, via `SetWindow`/`SetRect`) in a child window
  over that column, on the owner STA. That gives Finder's behaviour: it
  appears only for a single file, scrolls with the strip, takes no fixed
  space, and uses Explorer-quality previews. On leaving column mode,
  fallback or unload, the pane is restored as the user had it. Handlers are
  unloaded with `Unload` and drained before the DLL unloads. Without a
  handler, the column falls back to the mod's thumbnail and properties.
- Either way, the user's pane setting remains the on/off switch for the
  preview. The mod only decides where and when it's drawn.

**Tests to add:** `SHOpenFolderAndSelectItems` on a private fixture folder
(root = that folder, item focused); Up from the first column prepends exactly
one column and keeps selection; Left at the namespace root is a no-op;
library and zip parents come from `IShellItem::GetParent`.

## Windows mapping

| Finder | Explorer equivalent in column mode |
|---|---|
| Right / Left | Same; List view's own wrapped-column arrows aren't needed, because each column scrolls vertically |
| Cmd+Down / double-click | Enter / double-click, through the native view (opens files, enters folders) |
| Cmd+Up | Alt+Up; Backspace keeps Explorer's meaning |
| Back / Forward | Alt+Left / Alt+Right, Explorer's history |
| Space (Quick Look) | No equivalent; Explorer's preview pane stays independent |
| Column order | Mirrored in RTL layouts: the path grows from right to left |

## Reconciliation model (the main question)

**Rule: the focused column is the native view.** Every other column is a
GPU-drawn, read-only view of an ancestor folder (or of the selected child)
and is never shown to Explorer as a view.

- **Native tab's folder** = the folder of the focused column. Selection, focus,
  rename, delete, clipboard, context menus, Enter, sort changes, status bar,
  accessibility and the address bar all keep going through the existing native
  integration, unchanged.
- **Moving focus to another column** (Right, Left, or a click) calls
  `IShellBrowser::BrowseObject` on that column's folder with
  `SBSP_WRITENOHISTORY`, so arrowing doesn't fill the Back stack (to be
  confirmed in the spike), then selects the path item through the existing
  native selection code. The mod's navigation-transition path already keeps
  the old frame on screen until the new view is ready, so columns don't blink.
- **Ancestor and child columns** are enumerated on the tab's own background
  lane with `IShellFolder::EnumObjects`, keyed by PIDL. They use the existing
  icon and thumbnail pipeline and caches, and each column has its own
  `SHChangeNotifyRegister` subscription, so renames and deletes in an ancestor
  update its column. Each column belongs to its tab; nothing is shared across
  tabs.
- **Sort**: read the native `IFolderView2::GetSortColumns` and apply the same
  property and direction to the other columns with the mod's existing
  shell-property comparator. Changing the sort in the focused column
  re-sorts all of them. Groups: show none in the non-native columns, and never
  change the native grouping, which Explorer saves per folder.
- **Acting on a row in a non-native column** (right-click, drag onto a
  folder): make that column native first, as Finder does. To avoid waiting for
  navigation before a context menu or drop target can appear, the first step
  can use the folder's own `IShellFolder::GetUIObjectOf` (`IContextMenu`,
  `IDropTarget`). These are the same Shell objects the native view would use.

**Rejected:** keeping the native view at the root and drawing every column
ourselves. It would cut selection, rename, the status bar, accessibility and
the address bar off from the real view, which goes against how the overlay
reconciles with Explorer.

## Decisions (owner review)

1. **Saved view modes: the chain overrides the presentation, never the
   setting.** A chain starts at a folder whose native mode is List with the
   option on. Every folder reached through the chain is drawn as a column,
   whatever its saved mode; the mod never writes a mode or icon size to
   Explorer. The native view underneath shows that folder's own saved mode,
   hidden as usual. If the user picks a view mode while a column is focused,
   the chain ends and they see that folder's native look. Navigating from
   outside the chain (address bar, sidebar, Back/Forward to a folder that
   isn't in the chain) ends it; the destination starts a new chain only if it
   is itself in List mode.
2. **The overlay leads, the native view catches up.** The focused column is
   the folder Explorer is navigating to. The overlay shows the column's own
   enumeration immediately; the native view is asked to navigate and is
   reconciled once it's ready (order, selection, identity). Actions that need
   the native view before it's ready (rename, Enter, delete, clipboard) wait
   for it, or use the folder's own `GetUIObjectOf` objects where Explorer
   would.
3. **Latency** is covered by benchmarks (column move to first frame, and
   native catch-up), reported as CPU and offscreen measurements, not as
   displayed frame rates.
4. **Special namespaces play along.** If a child reached through the chain
   is a zip, library, cloud folder, This PC or a network location, it becomes
   a column like any other, using its Shell enumeration. The chain never
   breaks partway. Only entry points without a parent path (search results)
   don't start a chain.
5. **Memory and enumeration: only on demand.** A column is enumerated only
   when it's shown. No prefetching of sibling or child folders. Typical
   folders (a few hundred items) fit the existing per-tab pipeline. A closed
   column releases its data; icons stay in the tab's shared, budgeted cache.

**Remaining risk:** Narrator sees only the native (focused) column until the
other columns get UIA providers.

## Architecture: fragments or a new format?

Measured in 1.1.3: `ViewState` is about 1,200 lines of fields, and 789
functions take `ViewState&`. It mixes three things in one struct:
- **window and presentation**: the overlay HWND, D2D target, swap chain,
  native-host suppression, input, animation clock;
- **native binding**: `nativeHwnd`, `folderView`, Shell events, rename,
  selection sync, column-header drag;
- **folder model**: entries, sort, groups, selection mirror, enumeration
  generation, change notifications.

**Separate overlays per column (true fragments): not recommended.** Each would
need its own HWND, swap chain and native-host suppression. Only one can be
bound to the tab's single native view. Horizontal scrolling would mean moving
windows, cross-column animations and drag selection would cross window
boundaries, and focus would move between HWNDs. That multiplies the hardest
parts of the mod (lifetime, z-order, input continuity) per column.

**Copying `ViewState` per column: not recommended.** Most of its fields would
be meaningless for a column. It would also become possible for a column to
call native APIs on a view it doesn't own.

**Recommended: one host, many folder models.**
1. **Done (1.1.20):** `FolderModel` holds the per-folder data; `ViewState`
   derives from it as the bound model.
2. **Columns:** the tab's single overlay hosts an ordered list of column
   models. Exactly one is **bound** (the focused column, reconciled with the
   native view). The others are **detached** (own enumeration, read-only to
   Explorer). Moving focus swaps the bound role: the target model's rows are
   handed to the existing optimistic-navigation path while the native view
   catches up.
3. **Rendering:** reuse the existing List row painter, icons, text layout and
   selection visuals, drawn per column with a horizontal offset and clip.
   Horizontal scrolling reuses the existing horizontal scroll and animation
   state. There's one target and one input pipeline per tab, as now.
4. **Lanes:** columns use the tab's existing background lanes, each with its
   own cancellation generation, so closing a column cancels only its work.
   Tabs stay independent of each other.

So Miller columns are a **presentation of List mode**, not a new view format,
built on an extracted per-folder model.

## Remaining work

### Expandable folders (Details), still missing

- Convert the older `inline-dirs-live-*` tests (outside-changes, drop,
  return, native-handoff, stress, ...) from `Until` polling to completion
  signals (`Live::Flush` + `Live::Settled`), per tests/README.md.
- Selecting an item inside an expanded folder misbehaves (reported at 1.1.20;
  details to be collected). Treat as unimplemented behaviour for now and
  revisit as a bug after the remaining stages.
- Column auto-fit does not include the indentation in the Name width.
- UI-thread cost of a regraft grows with the folder: about 45 ms for 20,000
  rows (spike below). Avoid the full re-sort of the path lookup and the full
  row copy on every toggle.
- Themeable guide lines: thickness, color and pattern, read like
  `border-width` / `border-color` (THEMING.md); skip the line for zero
  thickness or a fully transparent color.
- Detached child nodes are still `InlineTreeNode`s; make them `FolderModel`s
  when Miller columns need detached models.
- Pre-existing fixed-language text found during the 1.1.21 audit: the view
  toggle's tooltip strings ("Switch to native Explorer view", ...). Replace
  with Windows' own strings or log, per AGENTS.md.

### Phase 0 spike results (1.1.20, Windows 11 26300)

- **`SBSP_WRITENOHISTORY`** (focused probe `inline-dirs-spike-write-no-history`,
  private `ExplorerBrowser` with its own travel log): root, child, then
  grandchild with the flag. Back landed on the child and Forward returned to
  the grandchild, so the flag did not keep the move out of history there.
  Miller columns cannot rely on it to keep column moves out of Back/Forward;
  check a real Explorer frame before choosing another approach.
- **Latency** (focused probe `inline-dirs-spike-latency`, quiet CPU, medians):

  | Items in the folder (and beside it) | Own-folder listing + attach | Inline toggle to grafted rows | UI regraft |
  |---|---|---|---|
  | 100 | 72 ms | 6 ms | 0.3 ms |
  | 1,000 | 68 ms | 9 ms | 2.8 ms |
  | 10,000 | 104 ms | 62 ms | 45 ms |

  Inline listings are cheap; the UI-thread regraft is the cost to fix.

### Miller columns

Shared model with expandable folders:

| Part | Miller columns | Expandable folders |
|---|---|---|
| Nodes (`FolderModel`) | One per column | One per expanded folder |
| Expanded set | A single path (one child per level) | Any set of nodes |
| Bound node (native view) | The focused column; moves with focus | Always the root |
| Projection | Path laid out horizontally | Flattened rows with depth |

- A node is enumerated only when shown; closing it cancels its work and frees
  its data; icons stay in the tab's shared, budgeted cache.
- The native sort applies to every node.
- Selection is limited to one column, the focused (native) one, so the status
  bar needs no change for columns.

Phases:
2. **Miller columns**: ancestor columns read-only, with the native view as
   the focused column; mouse navigation; RTL; DPI.
3. Columns: keyboard model, horizontal scrolling, column resizing, typing to
   select.
4. Preview column.
5. Context menus and drag and drop on non-native columns; spring-loaded
   folders in columns.
6. Optional UIA providers for detached nodes (columns and expanded rows).

### User options to add

- `Column view in List mode` (boolean, off by default).
- `Show preview column` (boolean). Labels from property-system display names.
- Column width: Finder-like per-column dragging, with a mod-wide default width
  derived from the DPI-scaled List column width Explorer already uses.

Each needs an `OptionCatalog` entry, an effect assertion and a `kCoverage`
entry.

### Other to do

- Auto-fit: give date (and possibly Size) columns their widest value as the
  fitted minimum, so they scroll instead of ellipsizing (separate from inline
  folders).

### Tests to plan (Miller columns)

Real private `ExplorerBrowser`, private fixture folders:
- Navigate down three levels and back up; check history, selection of the
  path items, and that the native and GPU lists are never shown together.
- Rename, delete and add files in an ancestor folder; its column updates
  through change notifications.
- Sort-change propagation; RTL mirroring; 96, 144 and 192 DPI as separate
  manifest entries.
- With each option off: List output matches today's pixels.
