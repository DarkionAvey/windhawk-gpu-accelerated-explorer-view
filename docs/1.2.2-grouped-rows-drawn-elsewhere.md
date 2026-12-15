# Grouped rows drawn away from their places, and row motion (1.2.2)

## Rows on top of each other

The tab's thread places rows for hit testing. The drawing lane has its own
list and finds the sections of a grouped list by group key.

A row inside an expanded folder has the group of its top-level folder. When a
listing changed only a row's size or dates (a save, a rename beside it), the
row took the listing's record in place, and that record has no group. The
tab's sections were not built again, so hit testing stayed right. The next
listing of the open folder published the rows. The lane built its sections
from them: the row without a group split its section into two with the same
key, and one took the other's place. Whole blocks were drawn pages away.

`ReplaceRowRecord` is now the one way to replace a shown row's record. It
keeps the row's level, arrow and group.

Second cause: group keys were ordered with `StrCmpLogicalW`, which holds
`.TXT` and `.txt` equal. Their rows mixed, so one key had several sections.
`CompareGroupKeys` orders equal keys by their exact text.

## Rows that jumped or vanished

- A commit captured only the rows on screen. A row that came into view had no
  old place and got an invented one. `RowsBefore` keeps the old list for the
  commit, and `CompleteRowCaptures` gives each row its real old place.
- A row that left the view was not drawn after the first instant. The motion
  now includes each captured row.
- A second listing during the motion captured only rows with their final place
  in view. `PresentedRows` adds those still on screen.
- An ungrouped sort that also scrolled the view had no motion.
- Motion is limited to one view height (`LimitRowTravel`). A row from far away
  otherwise shows on the last frame only.
- A row from below the view that ends above it (or the other way) started in
  the middle of the view, because the limit kept its end. It now goes from one
  edge to the other. A small window or a large zoom shows this often; a window
  that shows the whole list cannot.
- A file saved in view that sorts far away made the view scroll after it by
  many screens while the rows moved. Farther than one view, the view is now at
  its new place at once, and the rows move there.

## Scroll during the motion

A mouse-wheel sweep with outside changes (`scroll-sweep-*`) found one more
jump. `LimitRowTravel` judged the start of a long move at the place where the
motion began, but the end at its place after the scroll. When the user scrolled
during the motion, the end came into or left the view, the kept end changed, and
the row jumped (133 px in one frame at zoom 96, 200 px window). Now both ends are
judged in the view of the start, and the result moves with the scroll.

## Off screen at both ends

Log `logs/1.2.2-log-expand-downloads-far-slide.txt` (This PC, Downloads with 63
items expanded, view of about 16 rows). Two causes, one picture: a stack of
rows sliding through or out of the view.

- Rows with both ends out of view crossed the view from edge to edge, all from
  the same edge, one over the other. Now they do not move (`LimitRowTravel`).
- New rows of the expanded folder that end below the view also unfolded from
  the row under the folder, and slid out of view together. Now a new row that
  ends out of view gets no motion (`RegraftInlineTree`).

## Not explained

One run of the rename probe ended in an access violation in SHELL32.dll
(+0xba1c4), during two renames with no wait between them. 32 more runs did not
show it. It is not known if the mod has a part in it.

## Icon views and Miller columns

Stress tests in the icon views (`grid-layout-*`, `grid-sweep-*`) and on the
Miller strip (`miller-sweep-*`) found two more faults.

- `PublishTreeNames` returned at once when no expanded rows were shown. In an
  icon view the expanded folders stay open but their rows are not shown, and a
  re-sort orders the rows locally. The names model given to the drawing lane
  kept the old rows (first the 75 Details rows, then the old order), so the
  lane had no current rows. Now it republishes unless the model matches the
  rows, their order, the grouping and the folder.
- A Miller column scrolled to its end lost an item while its rows moved. The
  column became one row shorter, `ClampScroll` moved the view, and every
  moving row jumped one row on screen with it. Now `ClampScroll` starts the
  motion again from where every row, ghost and heading is drawn. (A first fix
  moved the motion's old scroll by d / (1 - p). That is exact only for a row
  that goes straight to its place: for a long move cut at the view's edge,
  `LimitRowTravel` then kept the other end and the row jumped.) The rows take
  one full motion time from there.

## Several changes at the same time

`miller-chain-*` gives each Miller column its own random events. Three more
programs (a writer, a deleter and a Ctrl+Z undo, each on its own thread) then
change the shown folders at the same time, also while the mod handles another
change, in all sweep tests. Faults found:

- A column's own Sort by did not move its rows while the column changed width:
  `FillMillerPane` took any column motion for the entrance. Only a sliding
  column (`Slides()`) now skips the row motion.
- A sort of the open folder sets `inlineTreeSortRevealPending` when an
  expanded folder is still listing. In Miller layout `RegraftInlineTree`
  returns before it clears it, so the view never came to rest. Miller layout
  does not set it now.
- A listing of the open folder samples the rows on screen when it is asked
  for. A row that another program renamed before the answer kept its old
  place, and the renamed row was sampled again: both mapped to one new row,
  and the stale place won. A sampled row that is no longer shown is now
  dropped.
- `StartRowTransition` returns when no row changes its index (a change of a
  size or date only). The commit had already stopped the running motion, so
  rows still moving snapped to their places. It now goes on when a captured
  row is not at rest.

No column was left over from a parent that changed, and no list kept a stale
item or missed a new one once the programs stopped.

## The item of interest

`target-*` tests go to one item (Back/Up, Show in folder, Miller columns to
Details and back) while the other programs change the tree. Faults found:

- A folder listing keeps the rows in view still (the viewport anchor). It
  called `SetScrollImmediate`, which stops a smooth scroll. A scroll that had
  not moved the view yet (Show in folder's reveal, a wheel notch just given)
  was cancelled. Now the anchor shifts the running scroll in place: same
  clock and curve, start and target moved with the rows. A view that already
  moved keeps its running scroll too (before, the listing stopped it there).
- Every folder listing cancels the selection reading on its way
  (`ResetMouseGestureForNavigation`). An import of Explorer's selection was
  lost: the earlier item stayed selected and nothing read it again. The
  listing now marks it to be read again against the new rows.

Back/Up and the Miller to Details switch held their item in every run.
