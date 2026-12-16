# 1.1.37 Ctrl+wheel and pinch: change the view

Option `Gestures.zoomGesture`: `zoom` (default, unchanged) or `viewMode`.

## Evidence

- Probe (private ExplorerBrowser, real `WM_MOUSEWHEEL` with `MK_CONTROL`):
  DefView alone only resizes icons, about 10% per detent, 16–256, switching
  Icon/SmallIcon at 33 px. In List, Details, Tiles and Content it changes only
  the icon size and never the view. So the view stepping comes from the
  File Explorer window, not DefView.
- User check in native File Explorer: Content → Tiles → Details → List →
  Small → Medium → Large → Extra large icons (the View menu order), and back.
- `IFolderView2::SetCurrentViewMode` sizes chosen by Explorer: List 16,
  Details 16, Tiles 48, Content 32. Icon views keep their size, so icon steps
  use the View-menu sizes 256/96/48/16 (the same presets `ApplyRowHeight` uses).

- Probe mod log (native Explorer, touchpad and touchscreen): both pinches
  reach Explorer only as `WM_MOUSEWHEEL` with Ctrl, in steps of 120
  (sometimes 240/360), on `DirectUIHWND`. Touch adds WM_POINTERDOWN/UP pairs
  but no gesture or DirectManipulation messages. So Explorer's threshold is one
  view per 120 of emulated wheel delta; the finger movement per 120 is set by
  Windows' pinch-to-wheel conversion. Probe 0.2 logs the touch contact span
  to measure it. The view-mode query of 0.1 failed (no view lines).
- Probe 0.2 (touchscreen, pinch out): one 120 step per span growth of
  median ln 0.150 (mean 0.151, range 0.123–0.191, 27 steps), about ×1.16.
  Native views per step: Content → Tiles (48) → Details → List → Small icons
  16, then icon size 18, 20, 22 … 31 → Medium 33 … 122, about 8% per step.
  `kViewStepPinchLog` = 0.15. Pinch-in was not recorded; it is assumed
  symmetric. The touchpad conversion cannot be seen from Explorer and is
  assumed equal.

## Implementation

- `StepViewMode` finds the current position (icon views: next View-menu size
  in the step direction), clamps at both ends, and calls Explorer's own view
  (`SetViewModeAndIconSize` / `SetCurrentViewMode`). Explorer's
  ViewModeChanged notice then drives the existing animated layout change,
  exactly as for a View-menu command. Logged behind the logging option.
- Inside the icon views (Small to Extra large icons), Ctrl+wheel and pinch
  zoom progressively as before, crossing the 16/48/96/256 presets
  (`ProgressiveIconZoom`). Zooming out at 16 px continues to List; zooming in
  from List enters Small icons, and the zoom continues from there in the same
  pinch.
- Ctrl+wheel outside the icon views: one view per wheel detent (`WHEEL_DELTA`).
- Pinch (touchpad and touchscreen, `ApplyManipulationPinch`): one view per
  pinch scale of ln 0.30: twice the native ln 0.15 measured above with
  `tests/explorer-zoom-gesture-trace.wh.cpp`. (A first value, ×2.52 per
  step, was too strict; the native value too sensitive.) The gesture still
  blocks panning while it lasts.

## Not verified

- Live behavior and the pinch threshold feel.
- No tests yet (draft review first): needs an `OptionCatalog` entry, an
  effect test and an `OptionEffects::kCoverage` entry.

## Edge feedback (Content)

Ctrl+wheel keeps Explorer's one view per detent; the doubled pinch threshold
applies only to touchpad and touchscreen pinch. A pinch that arrives at
Content stops there (its remaining motion is dropped). Only a pinch that
starts in Content and goes further in bounces: a DirectComposition scale
transform on the view's composition root (like Android scaleX/scaleY on the
main view), centred on the pinch, with no layout, scroll or row change. Its
factor follows a rubber-band curve, shrink = L*(1 - 1/(x*0.55/L + 1)) with
L = ln 0.15 (the native step), so it never reads as a view change. Release,
cancel, or a pinch back out animates the scale to 1 with the mod's UI
transition curve on the compositor clock (from StopTouch and the touchpad
release status). Ctrl+wheel at Content does nothing, as in Explorer.
