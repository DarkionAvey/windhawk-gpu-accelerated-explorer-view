# Explorer's folder placement under Sort by (probed at 1.1.29)

Measured on Windows 11 26100 with a standalone DefView host. It sets
`IFolderView2::SetSortColumns` and reads `Items(SVGIO_ALLVIEW|SVGIO_FLAG_VIEWORDER)`
once `DShellFolderViewEvents` fires `DISPID_FILELISTENUMDONE` (201). The view
re-sorts asynchronously: 214 (SortDone), 207 and 208 come first, and the order
can still be stale before 201.

The fixture held two folders and four files of different sizes and types.

## Findings

- `IShellFolder::CompareIDs` always puts folders first. The view decides
  placement, not the folder.
- With a single sort column, descending moves folders below files only for
  columns the folder compares itself. These are columns whose default column
  state has `SHCOLSTATE_PREFER_VARCMP` and none of SLOW, EXTENDED,
  SECONDARYUI or PREFER_FMTCMP: Name, Size, Attributes and the dates. Type,
  Kind, Ext, Authors, Tags, Perceived type and Folder path keep folders first.
- With two or more sort columns, folders stay first in both directions, for
  every key and whatever the secondary column's direction. Explorer's own
  Sort by menu always writes Name as the second column (see
  `probes/explorer/empty-space-menu-sort-group-status-count.md`), so a Sort by click keeps folders first.

| Sort | Folders, ascending | Folders, descending |
|---|---|---|
| Name / Size / Attributes alone | first | last |
| Type / Kind alone | first | first |
| any key + Name (same or opposite direction) | first | first |

The date-alone descending case could not be separated from the fixture's
timestamps, because its folders were newer than its files. The column-state
rule is applied to it.

## How the mod uses it

`folderPlacement = explorerDefault` follows these rules
(`ExplorerMovesFoldersDescending` reads the column state once per key, and
`EntryPrecedes` keeps folders first when the sort has secondary columns).
`miller-parity-arrangement` compares the open folder and a Miller column with
Explorer's own order, read at `DISPID_FILELISTENUMDONE`.
