# Case-folded path comparisons (1.1.35 audit)

In a case-sensitive directory, `Report` and `report` are two items. Every
`_wcsicmp`/`_wcsnicmp` that compares item or folder paths treats them as one.
Source: `1.1.35.cpp`; 175 case-insensitive comparisons, 85 of them on paths,
names or keys. Line numbers are those of the draft at the time of the audit.

## Fixed in 1.1.35

- Scopes (the view's own keys) compare exactly: `FindInlineTreeScope`,
  `CloseInlineTreeScope`, column and pane reuse in `RebuildMillerPanes`,
  the strip's path, chevrons, spinners, `InlineRowHasScope`, the folder-guide tip.
- Paths prefer an exact match over a folded one (`FindPathPreferExact`):
  `FindInlineTreeNode`, `MillerListRow`.
- `RenameInlineTreeItem` resolves the reported path to the view's spelling,
  then renames exactly. `InlineRowIdentity` matches renames exactly.
- Row motion after a tree rebuild: the place key (`placedKeys`) hashed paths
  case-folded, so `report` started its motion at `REPORT`'s old place. It now
  hashes exactly; the selection sets kept across the rebuild compare exactly.

## Also fixed in 1.1.35 (were remaining), by kind

All compare exactly now. Line numbers are those of the audit, before the change.

### 1. The tab's own folder (navigation identity)

`changedPath` in the attach path (~49854), `48528`, `38040`, `38071`,
`21796`, `21814`, `22839` (column layout), `36872` (menu folder), `14805`
(a listing result accepted for the current folder), `48748`, `49880`,
`49907`, `50107`, `50264`.

Effect: navigating from `Report` to `report` counts as the same folder (no
new listing, the old rows and layout stay). Highest impact.

### 2. Caches and memories keyed by folder or file path

`CaseInsensitiveFolderLess` maps: `RowDetailsCache::entries` (~2406),
`FolderCache::folders` (~2454), `inlineTreeMemory` (~5064). Also
`inlineTreeFolder` against `folderPath`: `15802`, `17401`, `18034`, `18369`,
`18740`, `45129`, `45190`.

Effect: `report` can show `Report`'s cached rows, details or expanded
folders.

### 3. One row or item looked up by path, no exact preference

`2009`, `12819`, `12874`, `12886`, `17473`, `17634`, `18699`, `18723`,
`18746`, `18771`, `18790` (`NoteInlineTreeChange`), `19264`, `19581`,
`31868`, `31869`, `32108`, `32185`, `33067`, `35393`, `35410`, `37578`,
`36300`, `36993`, `39004`, `39008`, `39013`, `39281`, `39899`, `41889`,
`41898`, `45215`, `45247`, `48506`, `50862`.

Effect: a Shell report, selection, focus, drag origin or reveal for one item
can act on its case-distinct sibling.

### 4. Correct as they are

Window class names, verbs, the This PC and Recycle Bin constants, drive roots
(`15603`, `49345`), `IndexedPathRow`/`GpuRowForNativePath`/`FindPathPreferExact`
(folded only as a fallback after an exact match).

## Rule

Two paths name the same item only when spelled exactly alike. Lookups over
many rows keep an exact-first, case-folded fallback (`FindPathPreferExact`,
`IndexedPathRow`, `GpuRowForNativePath`, the spelling resolved by
`RenameInlineTreeItem`). A folder spelled otherwise (a typed address) is listed
again once: nothing wrong is shown. `InlineTreeWithin` and `IsAncestorFolder`
are exact. The path-keyed maps use `FolderPathLess` (exact).

Also exact: the folder-size grouping (`sameFolder`), the navigation return
path, the open folder checked before a rename commits, the optimistic
navigation destination, the native selection paths (sorted and compared), an
edited item removed under the rename, and a renamed item's parent.

Still case-insensitive by design: collation in name sorting, file-type
(extension) keys, type-to-select, drive roots and This PC capacity targets,
registry folder-type names, window classes, verbs, DLL names.

## Shell parsing

`SHParseDisplayName` and `IShellFolder::ParseDisplayName` ignore case: in a
case-sensitive folder "report" resolved to "REPORT", so opening or selecting
"report" went to "REPORT". `SHParseDisplayNameExact` and
`ParseDisplayNameExact` check the parsed name; on a case-only difference they
take the item spelled exactly so from the (exactly resolved) parent
(`ExactChild`, which enumerates only then). `SameShellFolderIdentity` no longer
counts a case-only difference as the same folder. The `STR_FILE_SYS_BIND_DATA`
parses keep their names already and are unchanged.

## Explorer's view selection

Explorer's view (DefView) finds the item for `SelectAndPositionItems` and
`SelectItem` through its folder's `CompareIDs`, which ignores case: given the
exact ID of "report" it selected "REPORT" (found by `case-open-exact-folder`).
`SelectNativeItemsExact` reads the selection (or caret) back, at most the
items asked for, and only on a case-only difference corrects it by view index
in one pass. The selection commit, its fallbacks, the caret sync, the return
to the last folder and the inline reveal use it. `VerifyNativeSelection` no
longer counts a case-only `CompareIDs` match as the same item.

Regressions: `case-inline-expand-sibling`, `case-inline-rename-back`,
`case-open-exact-folder`, `case-miller-sibling-column`,
`miller-click-rename-column`. Not covered by a regression: the row motion of a
case sibling while one of them expands (an animation start position).

## Late Shell rename reports

The Shell reports a rename after the commit has already shown it. Two faults
(found by `case-inline-rename-back`):
- `RenameInlineTreeItem` took the first case-folded match when no item was
  spelled as reported: a late report of "Report" -> "other" renamed the
  sibling "REPORT" (two nodes then shared one scope; one never received its
  listing and the tree never settled). The fallback now needs one match that
  the file system no longer holds as spelled (`DiskSpellingOf`).
- `NoteInlineTreeChange` applied a report whose new name the file system no
  longer holds (renamed again since): it now only re-lists.
latest.cpp crashes in the same sequence (about half of the runs).

Under parallel load, 1-3 of 24 runs of `case-inline-rename-back` leave a
handle (`0x00100081`) on the fixture root after passing, as
`miller-rename-open-column` does. It needs both siblings expanded and two
folder renames in a row through Explorer's own view; one at a time, 12 of 12
were clean. Explorer's view then lists neither folder.
