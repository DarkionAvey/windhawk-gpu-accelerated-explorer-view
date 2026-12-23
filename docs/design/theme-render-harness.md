# Theme render harness

## Why

The theme tests call drawing helpers (`DrawTypeMarked`, `Text`,
`DrawThemeSurface`) with inputs the test chooses: a text color, opacity 1, a
hand-painted row. Production picks those inputs itself. A selected row passes
the contrast palette's translucent ink, and that ink's alpha faded the
DrawTypeSelect marker into the selection. The tests could not see it,
because the value that broke was the one they supplied.

The harness asks the mod under test to draw an item and judges only what
Windows shows. The test supplies settings and theme XML, puts real files
in a private folder, and drives the view through the APIs Explorer uses.
Nothing inside the mod is set, called or read by hand.

## Pipeline

1. **Scene.** A `ThemeRender::Scene` holds the theme XML, the mod settings
   (defaults, plus what the scene overrides), view mode, DPI, light/dark
   mode, RTL, accent, and the item names to create.
2. **Session.** Files are created under the test's private `fixture`
   folder. `OptionEffects::LiveExplorer` (genuine `ExplorerBrowser`,
   production `AttachView`) opens it. Settings reach the mod through the
   Windhawk settings host (`SettingsFixture` values, `Wh_ModSettingsChanged`).
   Accent, light/dark and DPI go through `StyleFixture`, which already
   substitutes the system queries.
3. **States**, each through the path Explorer itself uses:
   - selected: `IFolderView2::SelectItem` on the native view; the mod
     mirrors it as it mirrors any native selection
   - hovered: cursor placed with `PointerFixture` (leave and hover tracking
     through `HoverTrackFixture`), then `WM_MOUSEMOVE` through the dispatch
     hook. Typing hides the hover until the pointer moves, as in Explorer, so
     a scene moves it once after typing.
   - typed prefix: key messages translated by `TranslateMessage` and passed
     to the mod's dispatch hook, as `type-search-input` does
   - focused, pressed, dragged and the rest follow the same rule as their
     scenes are added
4. **Settle.** The test waits only for the mod's own completion state (idle
   work, accepted presentation sequence), as `LiveExplorer::Settle` does.
   Animations rest through the theme's own
   `global-animation-duration-scale="0"`. The mod's millisecond clock is held
   from the first key (`TickClockFixture`, process-wide), so a typed prefix
   never expires in real time while values are judged.
5. **Capture.** Windows.Graphics.Capture records the private frame window
   from DWM: the composition of every DirectComposition layer the mod
   presents, with the native list under it. That is the frame the user
   sees. The mod's back buffer is not read, because the visible result is
   composed from several surfaces.
6. **Locate.** Rows are the bands that differ between the view with no file
   selected and with every file selected, whatever draws the selection. An
   element is what differs before and after the state that shows it (typing,
   hovering, selecting), inside its row. Frame coordinates start at DWM's
   extended frame bounds. Nothing is located through the mod's layout helpers.
7. **Judge.** See below.

## Shared helpers

`tests/theme-render-harness.h` holds what every element's scenes reuse:

- `Session`: the private view at a chosen DPI, light or dark, with the
  input paths above; `LocateRows`, `Select`, `Move` (a held button drags),
  `Hover`, `Press`, `Release` (a click), `GroupBy` (the native view's Group by) and
  `CancelPress` (a held press, then capture taken away), `Type`, `SetTheme`;
  `Scene::checkboxes` turns on Folder Options' item check boxes;
  `Scene::images` writes one-color PNGs that Windows' thumbnail provider draws
- `ListSettings`, `ThemeDocument`: a list drawn by the theme alone, at the
  options' default selection (60%), hover (50%) and selected-hover (100%)
  opacities
- judges: `Blend`, `BlendDistance`, `Apca`, `ReadableOn`, `Changed`,
  `ChangedOutside`, `Majority`, and `Near` and `NotBlendOf` over a `Shape`
  (a rectangle with optional rounded corners)

`tests/theme-render-smoke.h` adds the list scene (`OpenList`: a selected, a
hovered and plain rows, with their backgrounds judged; `JudgeRowText`) and
the `DrawTypeSelect` and `DrawSelectionCheckbox` values. The checkbox scene
finds its boxes by diffing a theme whose boxes draw nothing against one with
opaque square boxes, then judges each state in the frame its input gives.
`JudgeSurface` judges any filled, outlined, rounded surface against a `Look`
(composed fill or gradient, border width and color, dashes, radius, an
optional mark such as a check), optionally only where it covers known
content; checkboxes, the drag rectangle, thumbnail frames and scrollbar parts
share it. A surface too thin for an inside is judged within its border. The
marquee scene judges the rectangle where the pointer went; the thumbnail
scene finds each artwork by its image's color. Header, heading and badge scenes
find their parts as the bands that change with one property (`ChangedBands`,
`ChangedRuns`) and judge text with `JudgeInk`: a set color reaches itself,
automatic ink reaches APCA 75 or is pure black or white where 75 is out of
reach.
Other elements on a list reuse `OpenList` and
its row judgments instead of their own scenes.

## Property coverage

For each element (`DrawTypeSelect`, `FillSelectionRect:*`, `DrawMarquee`,
`PaintGroupHeading`, `DrawColumnHeader:*`, `DrawScrollbar:*`,
`DrawThumbnail`, `DrawSelectionCheckbox:*`, `RenderItemTip`,
`DrawDriveBar:*`, `DrawInlineTreeBranch:*`, `DrawMillerColumnDivider`,
`DrawSwipeIndicator`, `PaintGroupBadge`), a scene catalog lists every
property the parser accepts and the values that exercise it:

- colors: opaque, translucent, fully transparent, `auto`, accent references
- lengths: 0, 1px, a fractional value, a percentage where it is allowed
- styles: every keyword (`solid`, `dashed`, `dotted`, `none`)
- shadows: zero opacity, a visible one
- light and dark forms of each

As with `OptionCatalog`, the list of properties is the parser's own, so a
property without a scene fails the coverage check. Each value is judged by
the effect it is meant to have, on the region it is meant to change:

| Property | Region | Expectation |
|---|---|---|
| `background` | the element's box | the configured color, blended only with what lies under it at its own alpha |
| `text-color` | glyph cores in the box | the configured color, exactly (white is white) |
| `border-color` / `-width` / `-style` | the ring at the box's edge | the color at that width; nothing for `0px`, a transparent color or `none` |
| `border-radius` | the corners | rounded at that radius; square at 0, with the artwork still drawn |
| `box-shadow` / `shadow-opacity` | outside the box | present, or nothing at zero opacity |
| `opacity` | the box | the background's alpha |

**Two judgments for each value:**

- **Region:** every pixel of the region must be a blend of that element's
  expected colors (fill, border, text, and the backdrop where the element
  is translucent or outside its box). A color that could not come from
  that set, such as the fill mixed with the selection, fails at once.
- **Isolation:** the same scene is rendered again without the property.
  Only the property's own region may change. A border change that moves
  text, or a text color that tints the fill, fails.

Every expected value is computed from the XML and settings, never from the
mod's helpers: alpha blends in sRGB, as Direct2D blends, and APCA for
automatic text colors, written again in the test.

## Constraints

- Every scene runs in its own process, `PARALLEL`. It has no input desktop,
  clipboard or user folders, and fails if Windows.Graphics.Capture is
  unavailable (a prerequisite failure, not a skip).
- Within 120 s: a manifest entry is one element, split further by DPI or
  mode where needed. The `DrawTypeSelect` entries take about 8 s each.
- Nothing depends on the machine: the scene's DPI is substituted
  (`StyleFixture::dpi`), the accent reaches the tab's palette lane
  (`StyleFixture::workerAccent`), and the light or dark host paints the
  scene's app background. Lengths are judged at the scene's DPI.
- An outcome is judged once its frame has been accepted; nothing polls for
  pixels.

## Measured

- DWM composes nothing for a window at -32000; both Windows.Graphics.Capture
  and `PrintWindow` return black or blank. The scene frame is placed on the
  primary monitor at the bottom of the z-order, `WS_EX_TRANSPARENT`, never
  activated. Occluded, it is still captured. A layered frame hides its
  DirectComposition children, so the frame is not layered.
- The view must sit in a `ShellTabWindowClass` window, as in Explorer
  (`LiveExplorer(..., explorerTab=true)`). With the browser control directly
  in the frame, the mod keeps that unknown window above its overlay and the
  capture shows only the native host's white.
- `LiveExplorer::Settle` passes when no newer frame was submitted. Scenes
  also wait for the mod's acknowledgement of its latest frame (`Presented`).
- The user's real cursor reaches an on-screen frame: `PointerFixture` holds
  the cursor off every monitor unless a scene hovers.
- Scenes use the Impact face (`Appearance.fontFamily`): thick glyphs give
  each letter solid core pixels, and a configured family is exercised.
- The first scene found a draft regression the old tests could not see: a
  Direct2D layer that kept row ink out of the marker also changed the
  antialiasing of the unmarked letters. Aliased axis-aligned clips replaced it.
- The list behind the mod is transparent: what shows under it is the host.
  Explorer's frame paints the app background; `ExplorerBrowserControl`
  (which Explorer does not have) painted white, so the host paints the scene's
  background. A dark scene also opts the host into dark mode as Explorer does
  (uxtheme ordinals 135 and 133, `DarkMode_ItemsView`).
- `TrackMouseEvent` follows the real cursor, which is not over the scene:
  without `HoverTrackFixture`, Windows posts `WM_MOUSELEAVE` at once.
- The mod reads the accent on the tab's palette lane, off the test thread;
  `StyleFixture`'s thread values did not reach it.
- The full `DrawTypeSelect` sweep found three mod defects: `border-style`
  dashed and dotted drew solid, and a square outline's outer corners were
  rounded by half the stroke (visible at 144 DPI). On latest.cpp the
  native-rows scene shows the selection blended into the marker
  (`#BFBFAC`), and the themed scene the row ink around the hovered letters.
- The `DrawSelectionCheckbox` sweep found two mod defects: the check kept its
  full-box size inside a themed border wider than the built-in one, and ran
  over it; and a translucent fill's check was chosen against the view
  background, not the selected row the checked box sits on. The built-in box's
  fill reaches the stroke's centerline, so its outer pixel is half fill, half
  row under the 80% stroke.
- `DrawMarquee` and `DrawThumbnail` showed no defects. Thumbnail borders grow
  outward, so a dashed border's gaps show the backdrop, not the artwork.
- The `DrawColumnHeader` sweep found two defects: a set `text-color` was
  muted to 60% on unsorted columns (only `auto` escaped), and the last
  column's divider was centered on the caption clip and cut in half. Omitted
  `border-opacity` keeps the subtle 1/15 (dividers) and 12% (rule).
- The `PaintGroupHeading` sweep found the title's set color drawn at 90%,
  and automatic ink dimmed by 0.9 below its APCA 75 target. On a midtone
  hover background pure white cannot reach 75; the ink is then pure white.
- The `PaintGroupBadge` sweep found the chip on fractional pixels, so its
  edges were partial rows; it is now snapped as the item checkbox is.
- `DrawScrollbar` showed no defects. Thumb geometry already lands on whole
  pixels; the resting thumb is 4 px at 96 DPI, so a 2 px border covers it.
  The built-in thumb grays are #A5/#95/#85 (light) and #75/#85/#95 (dark);
  the built-in track is the text color at 0, 9 and 17%.
- `DrawInlineTreeBranch` showed a seam: each row draws its own piece of the
  line, and `StrokeLine` put an odd-width line's flat ends on half pixels, so
  two half-covered ends stacked to 75% at every row edge. The half-pixel
  offset now applies across the line only. `DrawDriveBar` and
  `DrawMillerColumnDivider` showed no defects.
- Scenes open This PC by its Shell ID; the harness attaches it under the
  location name the hook resolves (`NamespaceLocation`).
- `RenderItemTip` needs the theme's tooltip font and the Folder Options
  "Show pop-up description" setting; the harness seeds Windows' own fonts
  into the style stand-in and keeps that setting on (`infoTips`). The
  built-in tooltip has 4 px corners, a downward shadow and no border. A
  shadow's spread was not snapped: at 144 DPI 3 px became a soft 4.5 px
  ring. Spread now lands on whole pixels, like the offset.
- `DrawSwipeIndicator` clipped each half with an aliased clip at the
  shape's own edge. The indicator rests between pixels, so one outer edge
  lost its antialiasing and part of its border (2 px measured 1.84 px).
  Only the shared midline is clipped now. Borders are judged by summed
  coverage, since the resting position is fractional.
- The mod follows `IFolderView2::SetGroupBy` on its own timer read.
  Explorer groups by name by first letter, and `.log` files share `.txt`'s
  type name, so scenes group by name with two first letters.

## Open questions

- Hover uses `WM_MOUSEMOVE` dispatched through the window procedure, not
  hardware input. Real hardware input would need the input desktop,
  which a parallel test cannot claim.
