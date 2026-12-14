# How expanded folders and Miller columns follow changes on disk (1.2.2)

## Before

The open folder had a file system watch. Expanded folders and later columns
depended on Windows' change reports, and the mod worked out from the type and
paths of each report what had left or arrived. Programs need not send a report,
and a report can name other paths than expected (a delete to the Recycle Bin
that names only the bin). So each file operation could fail in its own way. The
tests sent the reports themselves, so they could not show this.

## Now

- `TreeWatch` (watch lane, one per tab) watches with one recursive
  `ReadDirectoryChangesW` on the open folder. It covers every expanded folder
  and column below it. It exists only while one is shown.
- A folder outside the open folder (below This PC or a library) or behind a
  link is the top of its own recursive watch. An archive's folder is watched.
- A change names only the folder to list again. The listing decides the rows.
  Renames also give the old and new name, to keep expansion and selection.
- While a listing is on its way, one more follows it (`changedAgain`).
- More changes than the 64 KB buffer holds: every covered folder is listed.
- A new watch lists its folders once more, for changes made before it.
- Windows' reports only ask for a listing (`NoteInlineItemChange`,
  `NoteInlineItemRename`). A folder has its own Shell registration only if it is
  an archive or namespace folder, or if the file system watch is not possible
  (a share that refuses it) or not wanted (a removable drive below This PC: an
  open handle refuses "Safely remove").
- An item that turns out to be missing has its folder listed again.

## Measured (Windows 11 26300, NTFS)

| | Result |
|---|---|
| A watch handle in each expanded folder | a parent folder cannot be renamed (access denied) |
| A Shell registration for each folder | about 8 handles and 12 ms each; the same refusal |
| One recursive watch on the open folder | one handle; parent folders can be renamed |
| Recursive watch on all of `C:\`, 30 s, normal use | 26 wakes for names; 53 with sizes and dates; about 16 ms CPU or less |

## Not tested

Removable drives below This PC, and network shares (also ones that refuse a
watch). Windows writes an archive about one second after a drop into it; the
column follows that write.
