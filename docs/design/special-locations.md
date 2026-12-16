# 1.1.29 special-location audit

With expandable folders and Miller columns, a row can be an ordinary
filesystem item while the open folder is This PC, a library or another
virtual root. The rule applied here: a restriction that exists because of the
open folder applies to that folder's own rows only. A row with its own folder
(an inline child, `treeDepth > 0`; a Miller column row, `treeDepth = column`)
behaves as it does under a filesystem root.

## Lifted

| Area | Before | Now |
|---|---|---|
| Expandable folders in Details | `InlineTreeLayout` excluded This PC | Allowed |
| Rename start (`BeginRename`) | Refused every row under This PC | Drive rows still go to Explorer; other rows rename |
| Rename commit (`FinishRename`) | Required the open folder to be a filesystem path; silently rolled back | A row with its own folder renames there |
| New item rename (`TryStartCreatedItemRename`) | Refused under This PC | Allowed |
| Change subscription | This PC never subscribed; entering This PC kept the previous folder's | This PC subscribes, with subfolders, on entry |
| Removal reports | A recycle under This PC reports only the Recycle Bin copy | Each folder expanded under a non-filesystem root subscribes to its own changes |
| Item updates (`QueueShellItemUpdate`) | Dropped under This PC | Dropped for drive rows only |
| Metadata (`QueueVisibleDetails`) | Type/capacity columns skipped for every row | Skipped for drive rows only (`DetailRequest::thisPcRoot`) |
| Metadata cache (`CacheRowDetails`) | Off under This PC | Off for drive rows only |
| Item tip size | Hidden under This PC | Hidden for drive rows only |
| This PC refresh (`RefreshThisPcRows`) | Compared drive rows with all rows; a value update dropped children | Compares and updates drive rows only |

## Kept (open-folder behavior, not row behavior)

- Drive projection, capacity, drive tiles and drive bars (`RefreshThisPcRows`,
  `QueueNativeRows`, `DriveTiles`, `LayoutDriveBar`).
- Recycle Bin: no folder opening and no rename. Folders there do not expand.
- Native rename editor adoption (`AdoptNativeRenameEditor`): only This PC's
  own rows use Explorer's editor.
- Early navigation (`EarlyOpenCandidate`, Alt+Up): needs a filesystem open
  folder to predict its destination.
- `RevalidateActiveSort`: This PC's root order comes from its projection;
  expanded folders sort through their own listings.

## Tests (added: `library-inline-changes`, `library-miller-changes`, `this-pc-expanded-changes`)

Private fixtures only. A library saved in the fixture is a virtual root whose
locations are fixture folders, so it exercises the non-filesystem paths
without touching user data:

- library root: rename, delete (Recycle Bin and permanent), move out, create,
  in an inline child and in a Miller column, each judged against the Shell's
  own listing of the folder;
- library root: Type and Date columns resolve for inline children;
- This PC: reach the fixture by expanding This PC, its drive and each folder
  down to the fixture (reads real folders, writes only in the fixture); one
  rename and one delete, plus a drive-row value update that keeps the
  expanded children.
