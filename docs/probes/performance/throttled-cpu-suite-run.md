# Throttled CPU (5 W): failures and their status

The CPU's power is limited to 5 W; at full load the CPU and integrated GPU
together normally use about 90 W. The GPU has its own power budget, which
is not set here but is slowed by an unknown amount too, so CPU and GPU work
do not slow by the same factor. This is a true power limit, not an
artificial cap. A struck-through entry is settled; its line
says how.

Runs so far:
1. `test-mod.bat -SourceFile 1.2.4.cpp`, default parallelism: 597 passed, 79
   failed (10 on a check, 69 at the 120 s limit).
2. The 69 again with a 300 s limit (scratch runner; the repository's 120 s
   limit is unchanged): 53 passed, 16 failed.
3. Traced runs of the Miller sweep and chain tests (scratch copy of the mod
   with trace output): see the sweep entries below.
4. The 14 still failing, from the scratch clone with a 600 s limit, the rename
   child wait relaxed and every step logged with its time: 8 passed, 6 failed.
5. The six option-live-sweep tests alone, with CPU time per step: all passed.
6. Night of 21 Dec, 5 W: the Miller sweep and chain tests, traced, three
   rounds each with no time limit. All eight chains passed every round.
   miller-sweep-900-400-none failed twice at the same step (sort by name
   descending, tick 103): "a row appeared in the middle of the view".
   miller-sweep-1400-700-type failed every round: "a column was not
   scrolled to both ends" (column 0 reached 1824 of 4209 px in 80 turns).
7. Same night: the full suite (test-mod, 1.2.4 with the zoom work and the
   private key state): 577 passed, 101 failed (81 at the 120 s limit, 20 on
   a check). Rerun alone after two fixes (below): attached-lifecycle,
   touch-input, namespace-item-mutations, periodic-capacity-refresh,
   folder-preview-artwork, native-date-group-parity,
   external-selection-change-target, view-paint-done-native, the three paste
   tests and theme-render-tree-branches-96-light pass.
8. Same night, after the fixes: the full suite again: 573 passed, 105 failed
   (87 at the 120 s limit, 18 on a check). Against run 7, 13 tests newly
   failed and 9 passed; the clipboard and theme-render tests swing both ways
   between the two runs, so most check failures here are contention at 5 W.
   scroll-sweep-zoom-420-32 still failed once: a row moved 2.2 px when a
   listing ended a motion at 99.5 % without starting a new one (open).
9. 22 Dec, focused set only (from here on): the 94 sweep, chain and live
   tests (miller-sweep, miller-chain, scroll-sweep, inline-dirs-live,
   this-pc-expanded-changes), scratch clone, 600 s limit, 5 W. 91 passed;
   failed: this-pc-expanded-changes, miller-sweep-900-400-none,
   inline-dirs-live-parity-undo. Then three rounds of those plus
   miller-sweep-700-300-modified with a grouping-motion trace (below).
10. Night of 22 Dec, 5 W, with the three motion fixes: the 94 plus four new
   tests. 96 passed; failed: inline-dirs-live-parity-undo (then without its
   fix) and scroll-sweep-zoom-420-32-modified (600 s limit, below). A second
   round of the 11 Miller tests and the 8 scroll sweeps, four to five at a
   time: all passed.
11. 23 Dec, 5 W, 1.2.4 with every fix below: the focused set, the four new
   tests and the selection, rename and delete tests, 168 in all: 161 passed.
   The six rename-appearance tests ran out of their child's 120 s under load
   and pass with little load; inline-dirs-live-paste-waits-for-copy met a
   clipboard held by another program (below). Another round of the 11 Miller tests, the 8 scroll sweeps and
   the new tests: all passed. No full suite was run.

## Focused-set findings (run 9 on)

| Test | Verdict | Evidence | Fix |
|---|---|---|---|
| inline-dirs-live-parity-undo | **Mod bug, fixed** | Failed every time at 5 W. The list commits an Undo of a rename from its own disk watch, about a second before Explorer's view hears of it. Until then the view keeps the item selected under its old name. The mod read that name, found no row for it, and its recovery cleared Explorer's selection, so the restored item ended up unselected. | In 1.2.4: selected items that a listing no longer has are remembered. While Explorer's view still names one, the mod waits: no recovery, and Delete, Cut and Copy do nothing. The selection is read again on the Shell's report or by the idle check. 4 of 4 alone at 5 W, and the selection, rename and delete tests pass. Tried and failed: (1) asking for Explorer's selection right after the commit: it reads the old name and triggers the same clearing sooner; (2) waiting in the import only: the worker's completion handler took the wait for a failed commit and still started the recovery. |
| inline-dirs-live-parity-undo ("Undo did not change the folder"), library-location-rename-shortcut | Test defect, fixed | The Shell has one Undo stack for all processes. Beside rename tests, the test undid their last rename and broke them. | The undo test is now serial, on a new resource `ShellUndo`. Never run it beside a second suite. |
| miller-sweep-700-300-modified, -1400-700-type ("a column was not scrolled to both ends") | Test defect | A re-sort reveals the focused item or the folder expanded last (`RevealAfterSort`), so each sort restarts column 0 near its top. 60 ticks a sort turn a column about 14 to 20 times (100 px each); column 0 (110 rows, 3553 px) ended at 1404 px = 14 turns. | Done in the repo test: a sort goes on past 60 ticks while a column has not been to both ends, bounded by the turns its length needs. Passed at 5 W (125.7 s and 142 s in the clone: over the 120 s limit, to time at full power). |
| this-pc-expanded-changes | Test defect, fixed | Two faults. (1) The walk to the fixture expands the real `%TEMP%`, which every parallel test writes into, and the settle check waited for all expanded folders to be idle. (2) It waited for a Shell report of its own rename, which never comes: the fixture is inside the user's profile, and the Shell does not report that to a This PC view. Alone it failed 7 of 7; beside another test it passed, on that test's reports. The mod did list each change, from its own disk watch. | It waits for the fixture's own folders only, and for the mod's watch instead of a report. Passes in 12.6 s. The missing reports may matter for icon and column updates: see the TODO. |
| miller-sweep-900-400-none ("a row raced through the view in one frame") | **Mod bug, fixed** | A row whose end was exactly on the view's top edge: rounding of the scrolled end position flipped it between shown and not shown, so its travel limit changed in mid-motion. | In 1.2.4: the limit takes the whole way in document pixels (`RowTravel`). `row-travel-view-edge` fails on the old source and passes now. |
| miller-sweep-700-300-modified ("a row raced", run 3) | **Mod bug, fixed** | When a list shrank during a smooth scroll, the scroll's end was clamped but its curve kept the old distance, so it ran past the end (1595.66 of 1430) and snapped back. | In 1.2.4: `ClampScroll` recomputes the curve. `scroll-list-shrinks-details` and `-miller` fail on the old source and pass now. |
| scroll-sweep-zoom-420-32 (2.2 px snap, run 8) | **Mod bug, fixed in Details** | Starting a Ctrl+wheel zoom dropped the row motion that was running. | In 1.2.4: the motion goes on through the zoom. `zoom-while-rows-move` fails on the old source and passes now. **Known gap:** in Miller columns, and when pinching, rows still go straight to their places. |
| inline-dirs-live-paste-waits-for-copy, paste-dropped-after-its-copy | Won't fix | Fails about 4 in 10 at 5 W, also without this round's fixes. Another program holds the clipboard open when the Paste runs (`CLIPBRD_E_CANT_OPEN`), and the Paste is lost. | None, unless more evidence of destructive behavior is found. See "Won't fix" in the TODO. |
| inline-dirs-live-clipboard-commands | Machine state | Another program (KDE Connect, or Explorer with the installed mod) holds the real clipboard while the test reads it. | None. |
| scroll-sweep-zoom-420-32-modified (600 s limit, run 10) | Only slow | Alone it takes 187 s, and 177 s on the source without the fixes. Its background program adds files by the clock, so under load the list grows (24 500 px against 8 900) and the sweep has further to go. | None. Check its time at full power. |

## Next

1. Full power: the full suite, with the time of the new and the sweep tests
   against the 120 s limit; then build.
2. miller-chain-900-400 (below): not reproduced since the wheel-aim fix. Keep
   watching for it, no further runs planned.

## Likely mod bugs (sweep tests)

- ~~**miller-sweep-900-400-none**~~: fixed (passes at 5 W). The open folder's
  listing (column 0) started a dense row motion after a rename re-sorted one
  row 17 places (`~k-21`, row 36 to 19). A row with no capture of its own takes
  its start from the nearest captured row, here the re-sorted one, so a row
  drawn at y=-416 started at y=128. A capture that moves by more than the rows
  added and removed explain now counts as a far move: every row moves from its
  own old place.
- **miller-chain-900-400** (run 3, twice): "a row raced through the view in one
  frame" and "a row on screen vanished". Column 1 re-listed (same row count)
  while a row was mid-slide at y=51. On the next frame no motion was running
  and the row sat at its final place, y=355. Something ended the motion
  without starting a new one; the re-list code itself stops no motion.
  Traced every place that stops row motion: in the runs that still showed
  failures, only the open folder's listing commit stopped motion. Not
  reproduced since the wheel-aim fix (chain 900-400, 700-300 and 1100-500,
  twice, with the stop trace: each passed once, 84 to 103 s, and timed out
  once). Unknown whether the fix removed the cause (wheel turns aimed
  outside the window) or the timing did not line up. Still open.
- ~~miller-sweep-700-300-modified~~ (run 3): "a row raced through the view in
  one frame" (sort 10 up, tick 43): fixed, see the table above.
- ~~miller-sweep-700-300-modified, "a column was not scrolled to both ends"~~:
  a test defect. The test aimed each wheel turn 20 px inside the column's left
  edge, which is outside the window once the strip has scrolled more than
  20 px sideways: 90 of column 0's 100 turns went nowhere (twice, at 5 W).
  The sweep and chain tests now aim at the column's on-screen part and skip a
  column that is out of view. The listing commits were ruled out first (they
  only keep the rows in place, and a re-sort reveals the top). After the fix
  at 5 W: miller-sweep-700-300-modified and -900-400-none pass (81 s each);
  miller-chain-900-400 timed out at 120 s while the 600 s run shared the CPU,
  to rerun alone.
- ~~scroll-sweep-420-32-modified~~ (run 2): "a row on screen jumped when a
  listing arrived". On a still frame with no motion, a row moved one row
  height (406.5 to 436.0) as the document grew by one row.
  Cause (traced at full power, 3 failures in about 45 runs): a zoom starts in
  the middle of the sweep (`BeginAnimatedZoom` with 30 or 35 instead of 32).
  The test sends a plain wheel turn, but the mod also reads the real Ctrl key
  (`GetKeyState(VK_CONTROL)`), and the test does not use
  `ModifierFixture::Session`, so Ctrl held on the real keyboard zooms the
  test's view. The row height in the 5 W failure (29.43, between zoom
  steps) shows that run was mid-zoom too. A listing that arrives during the
  zoom is then committed without motion: `StartGroupingTransition` refuses
  while `zoomAnimating` (or when the row height changed), so the rows snap.
  That second part is a mod behavior a real user can hit (Ctrl+wheel while
  files change). Thirteen other test files send input without the fixture.
  Test fix done: every test thread now starts with a private key state with
  no key held (`ModifierFixture`), and `PointerFixture` reports no mouse
  button or modifier held outside a session; `attached-lifecycle` holds
  Ctrl+Alt through the fixture instead of `SetKeyboardState`. The mod fix
  (a listing during a zoom) is in 1.2.4 too.
- ~~Miller-chain 700-300 and 1100-500 re-list jumps~~: fixed in 1.2.4 (a
  column re-listing while it slides in now moves its rows).

## Timeouts

- ~~53 tests~~: passed with a 300 s limit (74 to 295 s): only slow. Among them
  22 of 24 viewport-layout, 14 option-live-sweep, all grid-layout, both
  option-effects, touch-input, native-multiple-rename,
  open-latency-benchmark, miller-chain-800-350, scroll-sweep 420-96,
  200-20-extension and 200-96-size, rename-appearance-comctl32-144 and -192.
- ~~8 tests~~: passed with a 600 s limit (run 4): only slow.
  viewport-layout-3600-96-up (244 s) and -down (238 s),
  group-layout-sorts-owner (352 s), option-live-sweep-tiles-startup-1
  (259 s), and with the child wait relaxed rename-appearance-user32-96
  (150 s), -user32-144 (96 s), -user32-192 (95 s), -comctl32-96 (93 s).
- ~~Over 600 s in run 4 (6), not hung~~: settled in run 5, only slow (see below). Each kept logging steps until it was
  stopped (last step 551 to 594 s), a step every 5 to 145 s:

  | Test | Steps done | Longest step |
  |---|---|---|
  | option-live-sweep-details | 26 | 79 s |
  | option-live-sweep-list | 18 | 103 s |
  | option-live-sweep-small-icons | 36 | 58 s |
  | option-live-sweep-medium-icons | 22 | 140 s |
  | option-live-sweep-large-icons | 19 | 145 s |
  | option-live-sweep-tiles | 17 | 139 s |

  A sweep is every option times every probe value, far more than 36 steps.
  The longest steps of medium-icons, large-icons and tiles all began at
  about 260 s, in different tests at once (Appearance.fontFamily and
  nativeGridTextPercent, while the rename tests also ran), which points at
  a machine-wide stall then rather than at one test.

  At full power (full suite, 20 Dec, two runs) the same six passed in 23 to
  48 s: details 27/32, list 23/23, small-icons 25/25, medium-icons 36/28,
  large-icons 43/35, tiles 48/43. At 5 W they need more than 600 s, over 12
  to 25 times longer. Only the CPU is limited; the GPU slows by an unknown,
  different factor. Measured slowdown, 194 tests that
  passed both at full power (20 Dec) and at 5 W: median 3.2x, 10th
  percentile 1.8x, 90th 5.3x, highest 9.0x
  (theme-render-appearance-options-144-dark, GPU rendering), then
  library-inline-changes 6.6x and preprocessing-benchmarks 6.5x. The sweeps
  are past even the GPU-heavy render test: a suspect (mod or test), not
  only slow.

  Slowest 5 W steps (all six sweeps): option changes that change text
  metrics, so every visible name is shaped and rasterized again:
  Appearance.fontFamily 54 to 145 s, nativeGridTextPercent 25/300 47 to
  139 s, rowHeight 32/96 57 to 103 s, fontSizePercent 20/44 48 to 59 s.
  Hypothesis: text is built for at most 1 ms of real time per paint, so a
  slower CPU (and a GPU slowed by another factor) needs more paints that each
  cost more. Next: the same
  six with step logging at full power, to compare step by step.

  **Run 5 settles it.** The same six alone at 5 W (nothing else running), now
  with process CPU time per step: all passed, 129 to 143 s, 118 steps each.
  The longest step took 6.4 s (Tiles, fontSizePercent=80). The step that
  took 145 s in run 4 (Large icons, fontFamily with spaces, during Ctrl+wheel
  zoom) took 1.0 s. CPU time keeps pace with wall time (often more:
  several threads), so they compute, they do not wait. The run 4 times came
  from sharing the CPU with eight other heavy tests (the rename and
  viewport-layout-3600 tests). Not a bug: slow at 5 W, 3 to 6 times their
  full-power time, as the rest of the suite.

## Formerly unclassified: none is a mod bug

Run at 5 W on 23 Dec, two at a time.

| Test | Verdict | Evidence |
|---|---|---|
| graphics-isolation, dense-grid-drawing | Test defect, fixed | Text is prepared for 1 ms per paint, and the tests allowed 100 and 300 paints; at 5 W they need 134 and 510. They now go on while every paint adds text (counted) and fail at the first that does not. Both pass. |
| native-menu-interaction, native-menu-delegated | Only slow | 92 s and 112 s; the child process gets 60 s. Unchanged: far inside it at full power. |
| provider-selection, external-selection-change-target, view-paint-done-native, theme-render-tree-branches-144-dark | Only slow under load | Pass with little load (49, 11, 17 and 177 s). |
| this-pc-expanded-changes | Test defect, fixed | See the findings table. |
| rename-appearance (6) | Only slow under load | The child gets 120 s; 65 to 79 s with little load. |

## Full suite at full power, 23 Dec: 679 of 682 passed

| Test | Verdict | Evidence |
|---|---|---|
| scroll-sweep-zoom-420-32-modified | Test measured wrong, and hid a mod bug; both fixed | It took every row to be as tall as the list's rows; during a zoom rows are drawn 1 to 3 px taller or shorter. Measured as drawn, a row 1 to 2 px in view vanished in 16 of 60 runs: `LimitRowTravel` judged it by the new row height. With the fix 0 of 64. The corrected test still fails on the source before the end-of-motion fix (13 of 32). |
| (same test) run time | Test defect, fixed | The other programs' files made the list longer while it scrolled, so 2 of 80 runs passed 100 s. A folder now holds at most 24 of their items: 17 s median, 29 s longest. |
| theme-render-tree-branches-96-light | Mod bug, fixed | `SHGetFileInfo` returned nothing in 69 of 120 loaded runs; the fallback icon was 24 px with its padding, not the list's 32 px trimmed to 28x22, and stayed. |
| miller-copy-as-path | Test defect, fixed | Read failed with `CLIPBRD_E_CANT_OPEN` in 3 of 30; 0 of 40 now. |

## Tools kept for later

- CPU cap wrapper (job object, below-normal priority), not yet calibrated
  against 5 W: `scratchpad\cpucap\Invoke-Capped.ps1`.
- Scratch clone with relaxed limits (runner 600 s default, up to 1800 s;
  rename child wait 1800 s): `scratchpad\clone`.
