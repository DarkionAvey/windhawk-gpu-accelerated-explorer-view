# Long paths (past MAX_PATH)

Read from the 1.1.39 source. No code was changed. Line numbers are from 1.1.39.cpp.

## Safe

- Path storage is not limited: `ShellPathStorage` is 32768 characters, paths are `std::wstring`, and `IsTargetPath` accepts up to 32767 characters.
- Path joining and splitting (`JoinPath`, `InlineTreeParent`, Miller column folders, tree scopes) is string work with no fixed buffer.
- Shell APIs (`SHParseDisplayName`, `IShellFolder`, `SHGetPathFromIDListEx`) have no MAX_PATH limit in the mod's code.
- The `MAX_PATH` buffers at 8064, 36367, 51153 and 51562 hold module names only.

## What was at risk in 1.1.39

Explorer is not known to be long-path aware (`longPathAware` manifest plus the LongPathsEnabled policy). Check this first. If it is not, these plain Win32 calls fail for a path of about 248–260 characters or more:

1. Folder listing: `FindFirstFileExW(path\*)` at 14097 (inline and Shell-job listing) and 14739 (names lane). A deep folder, inline folder or Miller column shows "listing failed" or stays empty.
2. `GetFileAttributes(Ex)W` at 11618, 12675, 12911, 14595, 14750, 19069 and 51923.
   - 19069: a deleted item can be judged wrongly as present or gone.
   - 51923: the rename box for a new item may not open.
3. `DiskSpellingOf` (1285): `FindFirstFileW` and `GetFileAttributesW`. It returns `Unknown` (safe), but the 1.1.35 case-sensitivity protections then do not apply.
4. `SHGetPathFromIDListW` at 49705 (navigation pending): this old API accepts only MAX_PATH even with a large buffer. Use `SHGetPathFromIDListEx`, as the rest of the code does.
5. `root[MAX_PATH]` with `_TRUNCATE` at 36988: for a long path the copy reports truncation and the function returns false. Only the drive root is needed, so ignore truncation or take the root from the string.

## Result (1.1.40)

Findings while testing against a real ExplorerBrowser (not long-path aware):

- For a folder past MAX_PATH the Shell gives the path either in its 8.3
  short form (when every long name has an alias and the result fits) or in
  the extended form `\\?\C:\...`. Plain Win32 calls accept both. So 1.1.39
  already listed such a folder when it was the open folder.
- The failures are paths the mod joins itself: an open folder within
  MAX_PATH plus a child's name. 1.1.39 did not list such a child as an
  expanded folder or a Miller column.
- The Shell's change reports name items past MAX_PATH in the extended form,
  while the mod's joined paths are plain, so reports never matched rows.

Fix:

- `LongPathForm` gives the extended form for long plain paths at every plain
  Win32 file call (listing, attributes, `DiskSpellingOf`, the change watch).
- `ShellPathFromIDList` replaces `SHGetPathFromIDListEx` everywhere and gives
  the plain spelling, so Shell paths and joined paths compare.
- `SHGetFileInfoW` calls that use only the name (`SHGFI_USEFILEATTRIBUTES`:
  type names, hidden extension labels) are asked with the leaf name.
- `SHGetPathFromIDListW` (navigation pending, a diagnostic log) is replaced;
  the drive-root copy accepts truncation.

Tests: `long-path-listing`, `long-path-changes`.

Later findings:

- Item paths read from Shell items (`SIGDN_FILESYSPATH`,
  `SIGDN_DESKTOPABSOLUTEPARSING`) also come in the `\\?\` form; they go
  through `PlainPathSpelling` too.
- The Shell's change reports name an item past MAX_PATH by its 8.3 short
  path when one fits (`GP3F6E~1\...`). `ShellPathFromIDList` rebuilds the
  long spelling from the ID list's own names (no disk access, so deleted
  items work too).
