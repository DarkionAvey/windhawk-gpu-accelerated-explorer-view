# Native divider colors

Measured colors of Explorer's own dividers that the mod matches.

## Details column dividers (1.0.10)

The supplied screenshot has a background of RGB (30, 30, 30) behind the Details header. At rows 20, 40 and 55, its internal vertical dividers are RGB (55, 55, 55), while the main native navigation-pane separator stroke is RGB (42, 42, 42). The native separator also has neighboring edge strokes, so matching its main stroke does not reproduce its entire geometry.

The mod used the native header text color at 14% opacity for both internal dividers and the outer vertical rule beside the scrollbar. Keeping that theme color and reducing its contribution by `(42−30)/(55−30)` gives approximately 6.72% opacity. Both paths now share a 1/15 (6.67%) opacity. No fixed RGB fill or background sampling was added to rendering.

This is a contrast match measured from the supplied dark-mode screenshot. The foreground still follows the native theme and blends over the actual Explorer background. A corresponding light-mode capture is needed to verify the visual match there. Header text, the horizontal bottom rule, geometry, hit targets and animation fading retain their existing behavior.

## Miller column dividers (1.1.41)

Miller column dividers use the color of Explorer's own navigation pane edge
(the line between the navigation pane and the file list).

## Measured

PrintWindow capture of a live Explorer window at 168 DPI (175%), the row
across the tree's right edge:

- Dark: `13 13 | 20 | 2B 2B | 20 20`, then the list background (#1E). The
  core is #2B2B2B, two device pixels (one logical pixel), and it stays #2B2B2B
  over a #19 or #1E background: opaque, not a translucent ink.
- Light: two device pixels of #F7F7F7 on white.

## Not exposed by Windows

Searched without a match:

- `GetThemeColor` on every part, state and color property (3800-3829) of
  ExplorerNavPane, ItemsView, Header, TreeView, ListView, PreviewPane,
  CommandModule and their DarkMode_* variants;
- the same parts rendered with `DrawThemeBackground` (only expando glyphs
  contain the color);
- every immersive color name in the user's color set (uxtheme ordinals
  95/96/98/100);
- shellstyle.dll, ExplorerFrame.dll, shell32.dll and windows.storage.dll for
  the color values and "Splitter".

So the two values are constants (`kNavigationEdgeLight`, `kNavigationEdgeDark`),
one logical pixel wide. High contrast keeps the list's text color. A theme's
`DrawMillerColumnDivider` element overrides all of it, as before.
