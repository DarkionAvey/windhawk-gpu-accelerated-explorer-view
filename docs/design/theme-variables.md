# Theme variables (1.1.38)

## Purpose
Power users can change internal mod values through the `theme` setting, so
requests that do not need a real option need no fork. Variables are kept
apart from themable elements: they are attributes of one top-level
`<variables>` tag.

## Design
- **Parser:** `<variables>` is accepted only directly inside `<theme>` (not in
  an `<element>`) and takes no children. Repeated tags merge (last value wins).
  Error recovery keeps intact `<variables>` attributes.
- **Registry:** `Theme::CompileVariables` turns the raw attributes into
  `Theme::Variables` in the immutable theme snapshot. An unknown name or an
  invalid value is logged and ignored. Ranges match the matching option.
- **Wiring:** `LoadSettings` resolves each variable over its option or built-in
  value into the globals that the code already reads, and records it in the
  observed-settings map. A variable change therefore relayouts exactly as an
  option change does.
- **No light/dark forms:** a theme switch must never cause a relayout.

## Variables
| Name | Replaces |
|---|---|
| `view-edge-margin-start` | `Appearance.edgeMargin`, start side (`EdgeMarginStartPx`) |
| `view-edge-margin-end` | `Appearance.edgeMargin`, end side (`EdgeMarginEndPx`; Miller bar inset too) |
| `view-item-gap` | The built-in 4 px between item backgrounds (`RowInset`, half on each side; 0 to 400, drawn no further than the item's content: `ItemGapLimit`) |
| `view-item-gap-compact` | The built-in 0 px between list rows in Explorer's Compact view (the same limits); eases with the Compact transition |
| `global-animation-duration-scale` | The former compile-time `kAnimationDurationScale` |
| `view-single-click-hover-select` | Opt-out of the native single-click mode rest-to-select (default `true`) |

The margins are in reading order, so RTL needs no separate rule.
`kUiTransitionDurationMs`, `kScrollSmoothingDurationMs` and
`kHoverAnimationDurationMs` are now `AnimationDuration` values that apply the
scale at each use. The spring, wiggle, swipe-fade and touch-elapsed paths read
`AnimationDurationScale()`.

## Adding a variable
1. Add a field to `Theme::Variables` and a name to `CompileVariables`.
2. Resolve it in `LoadSettings` and add it to `observed`.
3. Document it in THEMING.md "Variables".
4. Add test coverage (catalog and effect), as for an option.
