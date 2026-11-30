# 1.1.25 – where an expanded folder's re-sort spends its time

Measured offscreen with a real ExplorerBrowser, uncontended (QuietCpu), on
`WinSxS` (19,870 rows) with `Manifests` (32,098 rows) expanded, sorting by
Type. Times are from the header click, median of three passes.

| Stage | ms |
|---|---|
| Explorer's `SetSortColumns` | 5–19 |
| Open folder re-sorted and committed | ~200–300 |
| Expanded folder: provisional rows applied | ~400–600 |
| Expanded folder: final order applied (idle) | ~840–1200 |
| Same folder opened directly, whole re-sort | ~284 |

Measured directly on the 32k rows:

| Step | ms |
|---|---|
| Shell identities (`ParseWithFindFacts`, every row) | 324 |
| Type sort with identities | 32–34 |
| Provisional name sort | 18 |
| One regraft of the 52k presented rows (UI thread) | ~95 |

## Causes
1. A re-sort lists the expanded folder from disk again (names lane), although
   only the order changed: about 150–200 ms before anything else happens.
2. The new listing has no Shell identities, so every row is parsed again on
   the layout lane: 324 ms of the remaining time.
3. A provisional result is published for rows that are already shown, which
   costs an extra full regraft on the UI thread (~95 ms) for no visible gain.
4. The node is re-requested only when the open folder's re-sort commits
   (`PrepareInlineTreeForFolder` in the regraft), so its work starts ~200 ms
   after the click, behind the open folder.

## Proposed fix
- A sort-only change re-orders the node's current rows on the layout lane,
  keeping their identities and resolved details: no disk listing, no identity
  parsing, no provisional result. Expected: ~35 ms of sorting and one regraft.
- A first expansion keeps today's path (listing, provisional rows, final order).
- Separately: one regraft of 52k rows costs ~95 ms on the UI thread
  (`tree.harvest`, `tree.graft`); worth reducing after the above.

## Result (implemented in 1.1.25)
`RequestInlineTreeNode(..., reorder)`: a sort change sends the node's listed
rows straight to the layout lane (`listed`, `refine`), keeping identities and
details. Same measurement: expanded-folder cost 837 ms -> ~240 ms
(inline 1059 -> ~430 ms; direct sort 255-415 ms). The timing regression now
asserts added <= 1.5x the direct sort. Remaining: the late start behind the
open folder and the ~95 ms UI regraft of 52k rows.
