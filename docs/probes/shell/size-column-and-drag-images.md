# Size column text and drag images

## Size text through the Shell (0.9.321)

- `StrFormatByteSizeW` bypasses mods that hook Shell size formatting, such as
  [Better file sizes in Explorer details](https://github.com/ramensoftware/windhawk-mods/blob/main/mods/explorer-details-better-file-sizes.wh.cpp)
  (it hooks `CFSFolder::_GetSize` to give folders a `System.Size`).
- Ask the Shell for the cell instead: `IShellFolder2::GetDetailsOf`, with the
  column found by `MapColumnToSCID` and `PKEY_Size` (no column number or
  localized title). Empty text is a completed value: ordinary folders stay
  blank.
- This is a fresh Shell request, not the hidden view's cache: it can start the
  other mod's calculations, so it runs on the tab's detail workers only.

## One drag image (0.9.337)

- `SHDoDragDrop` generates a generic drag image when the data object has none;
  a custom `IDropSource` does not stop that. With its own popup the mod calls
  OLE `DoDragDrop` directly with the same Shell `IDataObject`.
- The drop caption comes from the target's `DROPDESCRIPTION` (localized by the
  target); no operation strings are embedded.
- Segoe UI Emoji has no semibold face: weight 600 reports
  `DWRITE_FONT_SIMULATIONS_BOLD` and flattens the artwork's edges. Request
  emoji at regular weight.
- Active MacType overrides change the effective text mode; tests must read the
  effective mode rather than assume the raw Direct2D request.
