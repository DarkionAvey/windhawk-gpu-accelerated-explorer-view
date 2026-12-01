# 1.1.27 – click-to-folder latency

## Where the time went (1.1.26, user log 2026-12-01)

One click into `Downloads\Compressed`, touch input:

| ms after release | step |
|---|---|
| 0 | pointer up |
| +17 | the mod verifies Explorer's selection and sends Explorer's default action |
| +112 | Explorer has created the new folder's view (the mod hides it) |
| +~110 | Explorer's navigation message (`0x700` on `ShellTabWindowClass`) returns |
| +27 | the mod rebinds to the new view |
| +11 | first populated frame |

About 260 ms in total, of which about 220 ms are Explorer's own navigation on
the UI thread the overlay paints on. Back was instant because the mod shows
the previous folder before Explorer's navigation is queued.

## Change

- **Clicks and Enter on a local folder** start the same early display as Back,
  before Explorer is asked to navigate. Explorer's default action (its own
  navigation, unchanged) runs once the early rows are listed and painted: at
  the first published listing, a listing error, or the user's next input, so
  a slow volume never holds a click. Rows already in memory paint at once.
  Not used for archives, namespace items, modified clicks, "Open each folder in
  its own window", or volumes that are not fixed disks. If Explorer's
  navigation ends elsewhere or fails, the existing rebind/rollback replaces
  the preview.
- **Sort forecast** for a folder without a snapshot: the documented
  `SHGetViewStatePropertyBag`, opened with Explorer's own identity of the
  folder (its folder object's PIDL plus the child), returns the folder's saved
  state: `SniffedFolderType` in `Shell`, then `Sort` and `GroupByKey:*`,
  `GroupView`, `GroupByDirection` in `Shell\{folder type}`. `Sort` is a 16-byte
  header, a column count and `SORTCOLUMN` records (direction -1 descending).
  Without saved state: the order Explorer last confirmed for that folder type
  in this session, else the type's registered default view
  (`FolderTypes\{id}\TopViews`, read once). Each confirmation logs
  `[GPU sort] PREDICTION hit|miss source=...`; a miss re-sorts with the
  existing row motion.
- **Timeline log**: `[GPU navigation] OPEN_TIMELINE` gives selection verified,
  early display, rows ready, Explorer invoke start..end, first paint and
  Explorer's confirmation, in ms since the click.

## Measurements

Offscreen component benchmark (`open-latency-benchmark`, real ExplorerBrowser,
8 folders × 400 files, medians), not displayed frames:

| | 1.1.26 rows | 1.1.27 rows | Explorer navigation |
|---|---|---|---|
| first visit | 1695 ms | 22–24 ms | 0.9–1.7 s (machine noise, same in both) |
| revisit | 1785 ms | 8–19 ms | same |

Rows in 1.1.26 wait for Explorer's navigation; the offscreen ExplorerBrowser
is much slower than live Explorer, so live gains are about the 200–250 ms in
the log above. Forecast cost: 4.6 ms on first use in a process (folder-type
catalog), 0.1 ms after; Explorer reads the same bags constantly.

## Test isolation finding

Explorer's view state lives under `HKCU\Software\Classes`, served from the
user's classes hive: `RegOverridePredefKey(HKEY_CURRENT_USER)` does not
redirect it. Every ExplorerBrowser test leaves a `BagMRU` node for its
temporary folder (3,855 under Temp on the development machine). The new tests
feed saved state through `ViewStateFixture` instead of letting Explorer write.
