# Icons, thumbnails and folder previews from the Shell

Read-only probes of the Shell image sources (0.9.257, 1.1.36, 1.1.41).

## Image factory vs image list

- `IShellItemImageFactory` icon-only results can carry a faint frame around
  small centered artwork; their alpha bounds cover the whole canvas, so
  transparent-border cropping cannot fix the size. The same items' image-list
  HICONs are unframed (Rufus 46x43, ZIP 44x34 in a 48 canvas).
- Rule: request genuine thumbnails separately, use image-list HICONs for
  ordinary icons, read the image list's real canvas size before decoding, and
  keep the factory as last fallback.
- The factory can return a bitmap with no visible pixels (all alpha 0). Treat
  it as a failure so the icon fallback runs.
- For association keys (`SHGFI_USEFILEATTRIBUTES`) no per-item fallback
  exists: keep the first `SHGetFileInfoW` HICON until the image-list one is
  validated, or the icon is blank.

## Change broadcasts

- `SHCNE_UPDATEIMAGE` invalidates all icons and cancels pending first loads.
  Measured (`icon-image-broadcast-recovery`, 20 broadcasts, 12 rows): loads
  are delayed while broadcasts continue, but all icons finish afterwards. It
  is not a cause of permanently blank icons.
- `SHCNE_UPDATEITEM` can change both the base icon (cloud placeholders) and
  the overlay; a shared type key costs one job, not one per row.
- List thumbnails are keyed `@32|path`; targeted invalidation must include
  that key.

## Folder previews above jumbo size

- At 256 px every folder preview is transparent. From the Shell's thumbnail
  cache (`SIIGBF_INCACHEONLY`) some folders return a fully opaque image at
  320–512 px (black plate; grey for a hidden folder). Fresh folders are
  transparent. Default and `THUMBNAILONLY` requests at 32–256 px have real
  alpha.
- Rule (1.1.41): a folder preview above jumbo size with an opaque border is
  replaced by the jumbo art when that art is transparent. The cache is not
  modified.

## Folder content previews

Design and implementation: [design/folder-content-previews.md](../../design/folder-content-previews.md).

## Padded folder previews above the cached size

Measured on 2026-12-17 (168 DPI) with `IShellItemImageFactory::GetImage` on a
folder that holds a single .zip (no content preview):

- Default flags (`SIIGBF_BIGGERSIZEOK`, the folder-preview request): 64 px gives
  a 96 px bitmap, 128-256 px give a 256 px bitmap (224 px of art), and
  288-768 px give a **768 px canvas with the same 224 px art centred**
  (ink 272..495), and 800-1024 px a 1280 px canvas with it. Fitted to the slot, the art draws at about 30% of its
  neighbours' size.
- `SIIGBF_ICONONLY` returns the requested size with the art filling it
  (288 px: 253 px of ink) at every size.
- A sibling folder (`Programs`) returns its 256 px bitmap, unpadded, for
  every request above 256 px.

The mod treats art inside the central half of its canvas as padding and
uses the icon-only art instead (a canvas equal to the request is padded too).
