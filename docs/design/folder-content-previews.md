# Folder content previews

Showing Explorer's folder content artwork (folder previews) in the GPU view.
Shell findings about opaque previews above jumbo size are in
[probes/shell/icons-thumbnails-and-previews.md](../probes/shell/icons-thumbnails-and-previews.md).

## Design (1.1.29)

**Classification: feature request for native Explorer parity.** In 1.1.1, the GPU view explicitly excludes folders when requesting thumbnails, including in Large icons and Extra large icons. It requests folder icons and can display a folder-specific custom icon, but it never asks for the folder's content preview. The reported native-view toggle is consistent with that code. This is separate from the investigation into slow or missing file thumbnails. Release view policy · Release request path

The reporter observed the difference on Windows 11 22H2 with Icaros and Resource Redirect. Native Explorer displayed the expected artwork on that machine. Whether the public Shell image API returns the same artwork with that combination still needs a live comparison.

### What to change in the 1.1.29 draft

1. **Establish which artwork the Shell returns.** Use a private folder with a recognizable photo. Compare its native Large and Extra large icons with the bitmap obtained by calling `IShellItemImageFactory::GetImage` on the **folder itself**, at the same physical size, with `SIIGBF_THUMBNAILONLY | SIIGBF_BIGGERSIZEOK`. Also compare the default thumbnail-or-icon result and the icon-only result for a folder with a custom picture and one with a custom icon. This establishes which request yields the native composite and preserves customization before changing the worker. Let the Shell select and compose the contents. A child-file scan would duplicate that work and miss provider-specific choices. Current factory call · [Microsoft's GetImage contract](https://learn.microsoft.com/en-us/windows/win32/api/shobjidl_core/nf-shobjidl_core-ishellitemimagefactory-getimage)

2. **Use one folder-preview eligibility decision throughout the request.** Start with ordinary filesystem folders in Large and Extra large icons. Apply the existing list-thumbnail opt-in for list views and verify other thumbnail-capable layouts against native Explorer. Honor Explorer's icons-only preference. Keep drives and virtual containers on their existing provider-icon paths unless a native comparison establishes preview support for them. Feed the decision into key construction, visible demand and drag previews. The current view policy, cache key and drag request each exclude folders independently. A PIDL-backed folder also encounters a worker-side `SFGAO_STREAM` check intended for file thumbnails. Carry the eligible folder kind into that check while preserving its existing treatment of other namespace items. View policy · Cache key · Request and drag override · Stream check

3. **Keep the folder icon visible while its preview loads.** Use the existing tab-owned provider queue, size tiers, cancellation and upload budgets. A preview miss should resolve to the folder's own Shell icon, including a custom icon. The shared folder icon remains available as an immediate placeholder. Cache the outcome per folder, size and requested artwork so that a cached ordinary icon cannot suppress a later preview request at the same size, and a cached preview cannot leak into an icons-only view. A settled miss should survive repaint until a relevant change. Shared folder fallback · Cache reuse and admission · Worker fallback

4. **Preserve the Shell's finished folder artwork.** Carry the folder bitmap through the existing upload and scaling paths with its alpha and silhouette intact. Bypass file-extension decoration and photo-style clipping for folder composites. A folder named `Summer.mp4` must not acquire a video filmstrip or app badge. Preserve legitimate Shell overlays, selection, cut opacity and drag rendering. Check that the row and drag pile draw the same folder artwork after the async result arrives. Worker decoration · Job extension selection · Drawing policy · Drag refresh

5. **Refresh only the affected folder previews.** Reuse the recursive Shell notification registration. The filesystem handler already maps a changed descendant to its containing row for folder sizes, but gates that work on `FolderSizesUsed`. Share the mapping with preview invalidation while keeping the two kinds of work independent. Handle direct folder updates, child additions/removals/edits, and both parents of a move. Coalesce by folder identity, mark its cached preview tiers stale, cancel superseded requests, and keep the last drawable image until replacement. Visible demand should own the next extraction. This avoids turning a busy subtree into refreshes of every sibling or repeated folder-size queries. Registration · Containing-row mapping · Targeted invalidation

### Acceptance checks

| Case | Expected observation |
| --- | --- |
| Photo folder, video folder, custom folder picture, custom folder icon, empty folder | Compare each folder at the same size in both views. The GPU view shows the Shell-selected artwork, including the folder's own icon when a preview is unavailable. |
| Large and Extra large icons, then Small icons and Details with list thumbnails off/on | Switching modes or zoom tiers updates the artwork according to eligibility. The Windows icons-only preference suppresses previews. |
| Add, replace, delete or move the preview source while the parent remains open | Affected folders update after the Shell notification, including both parents of a move. Unrelated siblings retain their cached images. |
| Scroll, switch tabs, drag a selected folder and navigate away during extraction | Names and input remain responsive. Late results cannot populate a different folder or tab. |
| Windows 11 22H2 with Icaros and Resource Redirect, where available | Toggle the mod in the same folder and compare video previews and redirected folder artwork separately. Record the direct Shell bitmap if either differs. Third-party parity remains unverified until this comparison. |

Use private fixtures for implementation checks. The report's live Explorer comparison and third-party configuration require separate verification after draft review.

## Implementation (1.1.36)


### Shell probe (step 1)

`IShellItemImageFactory::GetImage` on the folder itself, private fixtures,
Windows 11 26300, sizes 16–256:

| Folder | `SIIGBF_THUMBNAILONLY` | default (`BIGGERSIZEOK`) | `SIIGBF_ICONONLY` |
|---|---|---|---|
| photo folder | composite; **fails on the first request** (`0x80030002`) | composite at every size | plain folder |
| empty folder | `0x8004B200` | plain folder | plain folder |
| custom icon (desktop.ini) | `0x8004B200` | the custom icon | the custom icon |

The default request gives the native result in every case, including the
fallback to the folder's own icon. THUMBNAILONLY is not reliable when cold.

### Implementation

- One rule, `FolderPreviewEntry`: an ordinary filesystem folder (`IsTargetPath`,
  not a drive root) in a thumbnail layout (`FileThumbnails`: grid views except
  Small icons, list views with the list-thumbnails option), unless Explorer's
  `SSF_ICONSONLY` is set (read with the other Shell click settings and
  re-read on setting changes). Virtual containers and drives keep their icons.
- The rule feeds the cache key (`preview:<path>`, sized as other keys), visible
  demand and both drag-preview contexts. Previews and icons have different
  keys, so one never stands in for the other when the icons-only option changes.
- Worker: `IconJob::folderPreview` makes `LoadShellItemIcon` ask for the default
  image, without the `SFGAO_STREAM` check and without extension decoration or
  photo framing. A failure falls through to the existing icon path.
  The shared folder icon is the placeholder while the preview loads.
- Refresh: a direct UPDATEITEM on the folder invalidates its preview. A change
  below a listed folder is mapped to that row by the existing containing-row
  mapping. When folder sizes are not in use it queues only a preview
  invalidation (`QueueFolderPreviewUpdate`, coalesced per folder, bounded with
  an overflow that marks all previews stale), not a details re-query.
  Both parents of a move are covered by the existing created/renamed mapping.

### Not verified

- Live Explorer comparison, Icaros and Resource Redirect.
- The descendant-to-row mapping in the Shell notification handler is not
  driven by a test; `folder-preview-refresh` starts at `QueueFolderPreviewUpdate`.

### Icons-only option

`FileThumbnails` returns false when `SSF_ICONSONLY` is set, so file thumbnails
and folder previews stop in every layout. `DragIconKeyContext` applies it to
the drag pile. The ShellState broadcast already re-reads the setting.
`StyleFixture` pins it off for live fixtures, so the user's own setting cannot
change test results.

### Tests

`folder-preview-artwork` (real Shell, red bitmap in a private folder: preview
has red pixels, empty folder and icons-only have none), `icons-only-option`,
`folder-preview-refresh`.
