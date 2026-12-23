# Test catalog

What each regression or focused suite checks, and what it does not establish.
Run any manifest entry with `--test <name>`; list them with
`background-regression.exe --list-tests`. Focused flags (`--touch`,
`--options`, ...) select the matching manifest entries. How to run and write
tests is in [tests/README.md](../../tests/README.md).

## View changes and direct manipulation

`view-events-roundtrip` and `view-events-this-pc-roundtrip` use a real private
ExplorerBrowser, navigate away and back, and change modes/icon sizes through
IFolderView2 with the HWND command observer deliberately unbound. They also
verify re-subscription when the same event source survives a folder-generation
change, and assert that mode notifications do not move focus. The This PC test
is an intentional read-only Shell integration probe using its known-folder PIDL;
filesystem destinations and all browser windows are private.

`view-morph-96` and `view-morph-144` compare intermediate icon/name rectangles
against the direct path between independently observed settled endpoints, in
both directions between Details, large icons, Tiles and Content, with RTL and
multiple grid columns. They include mid-flight reversals and shape capture.
`view-morph-directory-diff` deletes a real private file during a morph and checks
the surviving item's identity, icon/name position and removed-row ghost.

`touch-zoom-fractional-96` and `touch-zoom-fractional-144` check Content, Tiles and
drive-Tiles geometry against DPI/font arithmetic for fractional touch samples,
then wheel/trackpad takeover on a held animation clock.
`sticky-group-collapse-anchor` checks that collapsing a sticky heading retains
that group's own heading with expanded or collapsed neighbors, in Details,
Content and Tiles with RTL. These are component/COM integration checks, not
measurements of live Explorer smoothness or displayed frame rates.
`view-step-edge-band-target` starts the view-step edge band, drops the GPU
target and makes it again: the old transform and its shown value go with the
old root, and the new root gets its own transform at the band's factor.

## User options

`option-effects-list`, `-grid`, `-zoom` and `-appearance` use a real private
folder in an offscreen ExplorerBrowser, deliver each value through the
production settings handler and read back the GPU frame. Expected results are
independent of the renderer: row pitch and text size from DPI arithmetic,
capital height and filename width from a separate DirectWrite measurement of
the configured font, highlights checked to cover every glyph pixel with the
configured padding. They cover row height, list/grid text size, filename-only
and whole-item highlights, Ctrl+wheel and touchpad pinch, side margins, corner
rounding, colours and opacities, stripes, marquee, secondary text, dotfiles,
antialiasing (when no font customizer such as MacType is injected, only the
requested renderer mode is asserted), font family and middle ellipsis,
in Details/List/Small/Medium/Large icons at 96/144 DPI and LTR/RTL.

`option-live-sweep-details`, `-list` and `-icons` attach the production
overlay to a genuine DefView with images, a shortcut, an archive and
hidden/system files, then apply every value of every option through
`Wh_ModSettingsChanged` on a separate thread (as Windhawk does) while idle,
zooming, renaming, hovering/scrolling, pinching and dragging the scrollbar.
After each change they visit every item and check metrics, the renderer model,
the view toggle and folder placement; the details/icons sweeps also start a
view with each non-default value already configured. Values come from the
schema, so new options are swept without test changes.

Prerequisites fail explicitly: touch probes require a discoverable private
digitizer with nonempty Windows calibration (API/error/count diagnostics are
printed on failure), graphics probes require usable D3D/D2D/DComp targets, and
native rename color checks require a live visible editor, a nonempty client
update region and actual Windows paint delivery through `UpdateWindow`.
Native-key deferral uses scoped private modifiers/focus
instead of retrying against the user's input state or skipping rejection.

## Focused suites

`--test rename-vertical-alignment` checks native EDIT character positions
against the client and row centers in Details/List/Small icons at 96/144/192
DPI and LTR/RTL, including wrapping, edits, undo and font/row-size changes.
Private offscreen windows and substituted focus keep this independent of
desktop input; it does not establish live Explorer presentation behavior.

`--graphics` includes private offscreen pixel comparisons for Details metadata
and captions during real window resizing and horizontal scroll reversals in
LTR/RTL. Visible glyphs must match the fully exposed column; the window edge
clips text without changing its ellipsis. These checks do not establish live
Explorer presentation behavior.

`--additional-gestures` uses Windows' native touch recognizer and a private
ExplorerBrowser to check two-finger taps on items, below the last item and in
both side margins across Details/List/grid, 96/144 DPI and LTR/RTL. It checks
the shared right-click route, staggered release, cancellation, three-finger
and disabled taps, native folder selection/PIDL resolution, rejection of new-tab
requests in a tabless host without window activation, provider selection, orphaned capture recovery and parent navigation
within a private hierarchy. Mouse hit testing and
navigation cancellation are component checks; this does not inject desktop
mouse input or establish live Explorer behavior. Clipboard/focus stay substituted.

`--checkboxes` exercises selection against a private native ExplorerBrowser
using Windows' real touch recognizer. It covers disjoint item toggles, repeated
taps, the Shell Select All command, clearing selection and movement cancellation.
Withhold the actual checker worker to verify nonblocking UI input, then exercise
directory-watch insertions, removals, empty/repopulated folders and a real native
selection followed by a native/GPU view round trip.
Ctrl-modified item taps and native marquees share the mouse selection path.
Target checks cover full-height list gutters, doubled grid targets clipped to
each cell's leading half, mouse hit geometry, native touch toggles preserving
other selections, and separate single-click/double-tap opening areas at both
DPIs and reading directions.
Offscreen presentation readback checks list/grid checkbox pixels, instant
checked-item visibility, dark/light/high-contrast normal borders, bold ticks, stable
input-mode geometry and mirrored hit targets at 96/192 DPI. These are
component checks; live Explorer mouse/touch device behavior still needs hardware
validation. No global Explorer settings, user files, clipboard or focus change.

`--rename` includes native EDIT paint color checks for dark/light/high contrast,
font-metric centering with custom fonts and wrapped names, immediate reveal
from both horizontal edges, and actual window resize/move containment.
Grouped/ungrouped Details, List and grid layouts cover 96/192 DPI and LTR/RTL;
GPU readback checks the renamed item's selection through the presentation model.
These private offscreen component tests do not establish live Explorer rendering.

`--touch` feeds calibrated contacts through the production input boundary into
the real Windows Interaction Context recognizer. A private synthetic digitizer
supplies calibration; it never injects input into the desktop. No gesture
outputs or Windows input messages are manufactured. Coverage includes taps,
six double-tap activation cycles (varied system-relative intervals, positions,
press durations and delayed owner dispatch), timed and delayed-delivery holds,
native drag promotion waiting for actual mouse delivery, cancellation before
that delivery, bulk-selection release races, vertical pan with
1/2/3/5 contacts, one-finger marquee commit/rollback and contact changes,
two-finger column scrolling followed by edge-only history navigation through
the owning Shell browser, reversal before release, staggered/unequal two-finger
swipes, spring-driven bubble/chevron stretch, threshold continuity and vertical
follow without changing a locked history action, radial pinch/expand at different
separations and orientations, exclusive
pinch anchoring across layouts/DPIs/RTL, contact replacement/rotation rejection,
unequal and drifting pinches (including gradual movement below the per-packet
system slop), late second fingers after one-contact scrolling and same-pair
pan locking without replaying recognition distance or retaining stale feedback,
long same-direction swipes with converging/diverging finger spacing, within-view
Back/Forward arming, reversal and exact owning-Shell routing without inertial repeats,
vertical marquee in fitting directories, release-velocity flings, coalesced frames, capture
loss, divider fitting, animated scrollbar targets, persistent input ownership
and Explorer click/underline preferences. Scrollbar eligibility stays with the
original thumb hit for hold menus; native hold cancellation and manipulation
revoke it. Track presses retain capture through animation and continue as thumb
drags with the same contact, including release outside the track. Scrollbar
ownership stays with the original DOWN hit, including header/body entry, two-finger swipes, a remaining
contact, and simultaneous/staggered starts on the bars. Offscreen text checks also compare
underlined/plain mask variants with DirectWrite. Desktop feedback, modal
dragging, clipboard and focus are
substituted. DLL-unload tests also retire an actual native recognizer with a
hold deadline armed. OS message delivery and visual/device parity with live
Explorer require hardware validation; these are component tests.

Fling trajectories use frame-paced contacts with real QPC timestamps, native
release velocity and effective Windows deceleration. They run the real owner
message queue, compositor clock and presentation lane through the full stopping
distance, including renderer acknowledgement. A short fast flick must travel
farther than a longer slow drag. Successive flings add decaying momentum in both
vertical directions; new contact catches the list, and reversal/axis changes
discard unrelated momentum. Checks cover 96/192 DPI and LTR/RTL column scrolling.

Touch rendering checks also capture the real immutable presentation model and
paint it into a GPU target. They read marquee pixels in empty content starting
with focus on Explorer chrome, including perfectly vertical drags and foreground
loss. Gradual pinch checks require identical row/icon/text pixels at recognition
and fractional scaling only after further movement; list/grid and RTL are covered.
Scrollbar checks cover independent growth/reversal, large idle hit targets,
track leave, captured drags outside the track, capture loss and exact return to
idle pixels through the presentation model at 96/192 DPI in LTR/RTL. Last-row
taps also cover grouped and ungrouped lists, actual overflowing/fitting window
resizes, keyboard reveal and matching owner/renderer scroll extents. GPU readback
requires items to paint behind the horizontal bar before trailing padding scrolls
into view. Both scrollbar axes also check transparent thumb padding at each end.

Navigation panel checks keep both real-recognizer contacts inside 240-pixel-wide,
1,000-pixel-tall private windows at 96/192 DPI in LTR/RTL. They verify the one-third
commit cap, position continuity at activation, actual accent-colored GPU pixels,
single-opacity chevron joints in fractional entry and active poses,
zero color API calls during input/animation/paint, release-only navigation and
animation completion through the folder-reset path. Spring checks compare
different frame subdivisions, not a second implementation of the equation.
The existing style-event checks verify the accent update and translucent glyph
contrast. A private-fixture BMP records the active panel for visual inspection.

`--status-buttons` checks measured native/virtual controls, pending and warm
frame translations, actual Windows boundary feedback when enabled, stale resize
results and hidden/restored anchors. `--rtl-windows` also checks actual toggle
placement and measurement reuse through native moves in mirrored/LTR hosts.


The default source is latest.cpp. `--icon-alpha` compares real Shell icon decoding
with independent native bitmap bytes and transparent PNG references, plus GPU edge pixels
on dark/light backgrounds, RTL/LTR, Cut opacity and 24..256px sizes. Set
`GPU_OVERLAY_ICON_ALPHA_PREVIEW` to a PNG output path for a comparison image.
`--icon-sizing` exercises a private native ICO through the actual image-list
worker while its image factory supplies a framed fallback. It checks list zoom
cache reuse, presentation handoff, GPU target recreation and offscreen grid/list
fitting. Manual read-only `icon-source-probe.cpp` and `icon-pipeline-probe.cpp`
accept an explicit source item and private output location; normal tests never
read user folders. See the [sizing investigation](../probes/shell/icons-thumbnails-and-previews.md).
`--shell-provider` compares a private folder shortcut's items with its Shell
provider, including native identities, metadata, selection, hidden and empty
targets, sorting, and target change watching. It also runs under `--filesystem`.
`--provider-navigation` exercises real private provider hierarchies, including
nested archives, deep and empty folders, Unicode, return navigation, native/GPU
toggles, refresh, column catalogs, PIDL watches, and stale selection cancellation.
Default menus are native; command invocation is captured. Deeper archive roots
use private materialized copies so no associated application is launched.

`cold-view-*` build an Explorer-like frame (Home view without a file list,
classic view whose list Explorer shows before painting) and drive the
production paint/show hook with real window messages:
`cold-view-no-cross-thread-scan` asserts nothing inside a list's show or paint
reaches Explorer's process-wide ShellWindows registry (the hang with Home
content mods) and an unresolved view queues its discovery;
`cold-view-no-native-frame` asserts the list is collapsed as it is shown,
before any native paint; `cold-view-no-black-gap` asserts the view's host
stays visible until the overlay's first frame and the overlay replaces it
then, with the area never left uncovered.

`sort-forecast` decodes a folder's saved view state from the exact bytes
Explorer writes (fed through `ViewStateFixture`, never the user's registry),
compares type defaults with Explorer's own view of a folder it has no state
for, and checks damaged state and learned type orders. `early-open` clicks
folders in a real ExplorerBrowser: rows are shown in Explorer's order before
its default action runs, input releases a click still listing, and archives
and Ctrl+clicks keep Explorer's path. `open-latency-benchmark` prints click
to rows and click to Explorer's navigation for first visits and revisits; it
compiles against any version, for A/B runs (timings are not pass/fail).

`--paste-focus` routes archive Copy and frame/GPU Paste through a private
clipboard stand-in backed by a real virtual Shell data object and stream.
It asserts one command for a queued key across repeated accelerator tables,
dispatch, WndProc and reentrant menu resolution/invocation. Release/repress in
one tick, dispatch-only input, pending command deduplication, independent tabs,
empty/loading destinations, selected folders and editor/modal/stale-view guards
are covered without changing the user's clipboard or focus. Native command invocations are intercepted.

`--profile-identity-probe` is an explicit read-only OS integration probe of an
already-open Explorer profile view, discovered through Windows APIs. It checks
the actual names worker against the native provider and performs no selection,
navigation, focus changes or commands in that view. It is excluded from the
default private-fixture suite.

`--provider-selection` uses real offscreen ExplorerBrowser views of private
archives, delegated folders and ordinary directories. It checks selection and
focus in Details/List/grid, repeated echoes, external and bulk selection, and
GPU context-menu preparation with the forwarded window request intercepted.
These are routing checks of the active native HWND, screen coordinates and
deferred mouse/keyboard origin; they do not establish that a popup appeared.
`--native-context-menu` separately opens 36 real item/folder/mixed/background
popups on a private desktop across folders, ZIPs, delegated folders and three
view modes. It compares their displayed root commands/states with actual
visible-native reference popups, checks suppression and selection, and dismisses
the real menu loop. It never switches desktops or touches the user's focus or
clipboard. Actual WinUI mouse presentation, keyboard keytips and expanded
submenus require live Explorer input verification; see the
[native menu investigation](../probes/explorer/context-menu-hosting.md).
It also invokes the active Shell view's own background-menu command provider
through `IContextMenu`, using Windows-provided command offsets and column labels.
Details/List/grid sorting, pinned layouts, large/medium/small icon sizes, queued
view choices and grouping must reach the GPU model. Content/Tiles restore native
presentation and returning to supported modes suppresses it again. Refresh must
deliver the real native enumeration-complete event and revalidate GPU content
and cached metadata in Details/List/grid. Native Group by property changes,
direction reversals and None also verify surviving item positions, intermediate
item/header geometry, outgoing headings, immutable presentation models and
nonempty GPU heading sources across all three layouts. The mod's animation
clock advances through its shared duration; Windows handles each real command.
These
checks exercise real DefView command dispatch; they do not emulate mouse input
in the modern presenter. The unload suite verifies that the native command
subclass is removed before DLL retirement. See the
[command-routing investigation](../probes/explorer/context-menu-hosting.md).
`--gpu-lifecycle --after-graphics` runs the complete graphics fixture before
the lifecycle checks to help investigate failures that depend on prior tests.
Lifecycle failures include the phase and a bounded history of actual callbacks.
The graphics suite checks active/fading marquees above opaque item pixels and
pinned group headings in LTR/RTL Details/List/grid. Mode and row transitions
must put the marquee on the existing chrome plane using live viewport bounds.
These are offscreen GPU/source-plane checks, not live Explorer captures.
The graphics suite also compares selected GPU pixels while a real owned popup
is shown, hidden and destroyed, with substituted focus. It checks that menu
feedback does not grant list input or survive unrelated focus, modal/background
frames or stale folders. This is separate from the live WinUI check; see
[selection feedback](../probes/explorer/context-menu-hosting.md) and the
[asynchronous replacement handoff](../probes/explorer/context-menu-hosting.md).
`--selection`
also checks mixed path/opaque provider keys and alternate canonical PIDLs.
`--drive-bars` checks remaining-space inline tracks, wide/narrow resizing,
intrinsic label/font updates, fitting at standard/custom DPI, canonical
source versus live column bounds, moved Name columns, LTR/RTL, reversal and the
settled handoff, plus offscreen GPU source pixels.
`--smart-refresh` checks retained metadata with blocked providers, unchanged
results without repaint, changed and empty values, stale-result cancellation,
and independent This PC capacity updates. These are private component tests;
they do not operate a live Explorer context menu.
`--large-tiles` checks drawing backpressure at
one large icon per row, GPU sampling times and LTR/RTL Cut pixels. These are private
offscreen tests, not measurements of live Explorer or displayed frame rates.
`--dense-rows` publishes successive insertion scenes for a private 4,000-item
grid at 4,751 × 1,958 in LTR and RTL. It measures scene construction and DComp
commit separately, checks viewport culling and retargeted hit geometry, and
does not operate Explorer or measure displayed frame rates. It also runs as
part of `--dense-grid` and the full suite.

`--dense-grid` checks a private 1,003-item grid at the supplied log's
4,751 by 1,958 viewport size, including wrapped/trimmed names, selection,
fractional scrolling and LTR/RTL mask reuse without cache growth. It also
checks 96/144/192 DPI and measures cached icon lookup for long generated
provider identities. These are offscreen CPU submission and lookup
measurements, not displayed frame rates.
It also checks private provider frames with 1,024-character identities and
512 cached icons, exact size-tier keys, rehashing, reserved folder fallbacks,
and the original case/Unicode path comparison behavior.
Render-stage measurements separate opacity tracking, icons and labels, and
include a 24-step wrapped-label zoom. `--graphics` also compares resized native
layouts with fresh-layout pixels for fractional font sizes, wrapping,
middle trimming, opacity and RTL.
`--animation-continuity` runs the grid-zoom and view-mode retarget checks; their
instantaneous geometry comparisons use a scoped test clock without changing
production animation timing.
`--options` checks all exposed settings,
clipping measurements and real asynchronous resize fitting. Supported focused suites are --selection,
--graphics, --scrollbar-input, --navigation, --rtl-windows, --native-viewport, --live-sort and
--unload. Focused runs never publish or archive. The runner builds from a
selected-source header rather than shell-escaped macro strings, so source
selection works in Windows PowerShell 5.1 and PowerShell 7.

`--styles` checks native foreground precedence when theme/app backgrounds
disagree, repeated maintenance/settings refreshes, transient/invalid lookups,
high contrast, independent tab caches, malformed fonts, invalid sizes/DPI and
real offscreen text/chrome pixels. `--options` also checks failed accent and
wheel lookups.

It also counts color-provider calls during six real private directory jobs and
48 maintenance passes, checks coalesced system/theme/accent/dark-mode and mod
settings events, and verifies tabs update with the toggle button disabled.

It also asserts no periodic Shell visibility queries, coalesced sent settings
broadcasts, deferred inactive/animating tab updates and This PC visibility
reconciliation. A due production capacity timer uses a blocked synthetic volume
to check that capacity work stays off the UI and does not request device
identities on subscribed views; drive events and missing-subscription recovery
still request them. Rename focus-restoration checks use substituted state and
do not depend on the desktop foreground window staying unchanged.

`--column-bridge` checks cold/delayed native column acquisition, per-directory
content acknowledgements, unchanged scan publication and native frame/host
resizing through actual attachment. Published-model checks reject provisional
horizontal overflow while native column discovery/fitting settles; the vertical
geometry remains available.
The separate
`run-column-probe.ps1 -SourceFile <matching source>` performs an intentional
read-only inspection of running overlay column/readiness state. It requires a
matching loaded DLL version and never injects or sends input/window messages.

`--selection-ui` checks 1/2/64-item native selection resolution on tab-owned
workers, blocked-tab independence, silent equal-count replacement, deferred
Delete, navigation cancellation, immediate empty selection and unchanged idle
imports without repaint. It also measures duplicate mode reads and checks
pinned layouts and reentrant view replacement. `--selection-ui-mode` runs the
mode checks alone.
`--selection-ui-navigation` follows these checks with real private provider
navigation to expose interactions between queues and fixtures.

## Sorting and preprocessing

`--initial-sort` compares the GPU order to indices returned by a real private
ExplorerBrowser after saved Name/Size/Date sorts in both directions and a
two-key sort. It also exercises cached returns, native/overlay switches,
GPU header writes and the unsorted option. It never uses user folders or input.
Header checks also cover instant reversals/grouped layouts, replacement worker
generations, the internal interaction-animation switch and a native command
superseding a pending header sort. The real native-menu suite verifies that
context-menu reorders still animate.

`--preprocessing` creates real private directories with 1,000, 10,000 and 50,000
items, including folders, numeric and Unicode names, four extensions, different
sizes and timestamps. It runs unsorted loading and Name (both directions),
Modified, Size, Extension and Type sorting five times each. The full release
suite runs the 1,000/10,000-item cases three times each.

The same fixture also compares direct introsort, index introsort, index merge
sort and adaptive natural merge sort. `SORT_KERNEL` rows include item count,
sort, input order, algorithm, sample, sorting/permutation milliseconds and
comparison count. Inputs are the real enumerated rows, reversed enumeration,
a reproducible shuffle, sorted rows and reverse-sorted rows; copies and checks
are outside the interval. Extended runs use 50,000 items and three samples;
the release suite checks 1,000 items once. Secondary keys, stable equal-key
groups, small/odd runs and complete row metadata are checked against standard
sorts. Published path indexes are checked row by row; mixed private directories
exercise the shared-prefix hash fallback.

```powershell
.\tests\run-regressions.ps1 -SourceFile latest.cpp -TestArguments --preprocessing |
    Tee-Object -FilePath preprocessing-run.log
Get-Content preprocessing-run.log | Where-Object { $_ -like 'PREPROCESS,*' } |
    Set-Content preprocessing-run.csv
```

The CSV columns after the `PREPROCESS` marker are item count, sort, run,
provider binding, enumeration, sort, baseline preparation, snapshot preparation,
and request-to-ready time (all durations in milliseconds). Timings come from
the production workers' QPC spans; request-to-ready ends at the complete-result
publication marker, before delivery-queue insertion, and excludes observer polling.
Creation, correctness checks and fixture cleanup are excluded. Since 0.9.304,
baseline preparation builds the shared identity index and fingerprints, which
snapshot preparation consumes. Compare their combined cost across versions.
Worker startup, queueing, handoff
and unlisted bookkeeping also contribute to request-to-ready time.

These are warm local filesystem/component measurements. The harness does not
flush OS caches or measure live Explorer navigation, displayed frame rates,
network storage or third-party metadata providers. Compare runs on the same
machine, toolchain, filesystem and build configuration; keep raw samples and
medians/maxima as references. There is no machine-dependent timing pass/fail
threshold. Counts, ordering, path indexes and opt-out enumeration order must
still pass correctness checks. See [the original baseline](../probes/performance/preprocessing/baseline.md)
and [the sorting optimization reference](../probes/performance/preprocessing/optimized.md).

## Harness coverage

The harness covers:

- Thirty independent directory workers while ninety layout, property and icon workers are deliberately blocked. The test also fills more icon jobs than the former global queue allowed.
- Generation cancellation, preview coalescing, complete-result delivery, and asynchronous thread/context reclamation.
- No unsorted first batch for saved sorts/groups; metadata-backed sorts and unsorted navigation bypass blocked layout providers.
- Real sorting/grouping, cached row/index restoration, and background filesystem watch installation and delivery.
- Repeated Name/Date/Type/Size sorts while the property lane is blocked: previously resolved cells remain available before paint, including known empty values, offscreen rows and folder-cache returns, without duplicate provider requests. Column generations reuse existing keys; a newly added property requests only that key. Changed file metadata and Shell UPDATEITEM hints still invalidate the affected row.
- Baseline native host suppression through 100 unpumped show/style/resize cycles, visibility restoration and ownership cleanup.
- Separate graphics devices and composition targets, font refresh without target recreation, and recovery isolated to one overlay. This check reports a skip if graphics initialization is unavailable.
- Page Up/Down and Home/End scroll through intermediate frames and finish within the shared 180 ms duration, including native selection echoes. GPU pixel readback verifies persistent hover as keyboard selection arrives and leaves, identical mouse/keyboard overlap, and combined opacity above or below selection opacity.
- Actual SetCapture/ReleaseCapture delivery through the window procedure plus GPU pixel readback: hovered selection remains visually identical before press and after repeated releases at both combined-opacity settings. A running hover transition retains its clock. Release outside, actual capture theft, and WM_MOUSELEAVE still remove hover.
- Ctrl+wheel and pinch use the same 180 ms zoom transition. Checks cover fractional row/font/icon geometry, rendering, grouped and ungrouped center anchoring, hit testing, rapid retargeting and reversal, saved tab destinations, independent overlays, synthetic wheel suppression during pinch, and cancellation on navigation or a metrics refresh. Header formats and graphics devices are reused.
- GPU pixel readback compares the zebra background before and during deletion/insertion. Bands stay fixed while contents move. With empty rows disabled, only the trailing height animates; cancelling foreground motion leaves that animation intact, and overlapping changes continue from the last submitted height.
- Marquee selection scrolls upward and downward, releases outside the viewport, and survives native capture/selection reentrancy. Tests verify complete native groups over 64 items, first-item-only Shell batch fallback, additive batch recovery in at most five native calls, canonical identity despite changed cached metadata, rejection of a different set with the same count, unchanged viewport on selection echoes, obsolete-job cancellation, truthful reconciliation after rejected native commits, lost-capture rollback, independent selection lanes, and coalescing 10,000 Shell events into one pending notification. The fixture has 512 real files. The cached-metadata test writes only to the suite's temporary fixture.
- Safe provisional double-clicks, stable input across appended prefixes, and Escape retaining GPU view while enumeration is incomplete.
- Real native rename EDIT controls grow and shrink from live text in LTR/RTL, respect column bounds even below the normal minimum width, retain caret/selection, and resize after replacement, Unicode text and undo. The original filename stays unchanged until commit. Repeated pointer clicks leave a current fade's clock and the native selection transaction untouched; a multi-selection still collapses, and a known native mismatch still receives repair.
- Escape clears a Cut clipboard through EmptyClipboard, including during preview, optimistic navigation and This PC loading. Clipboard updates restore another tab's normal opacity. Copy data is preserved. Busy/failed clipboard cancellation retries without erasing newer data; deferred Cut commands are removed while other deferred commands remain.
- Copy and Cut share icon wiggle and viewport pacing in LTR/RTL, including association fallback icons; only Cut fades content. External clipboard updates cover same-path operation changes, replacement/clear/non-file data, plain CF_HDROP and atomic 9,000-item captures interrupted by newer contents. Private clipboard fixtures preserve the user's clipboard. List/grid paints verify same-path Cut-to-Copy opacity restoration.
- Vertical thumb dragging honors instant item-step/smooth scrubbing. Checks cover item thresholds in Details/List/grid, sticky-heading offsets, collapsed groups, monotonic progress and final partial rows. Horizontal dragging stays direct in LTR/RTL with either setting; track clicks and wheel input retain smoothing. Captured-pointer checks cover withheld/stale messages, endpoints, release and independent tabs. The scrollbar-input suite replays rapid track-to-thumb presses (DOWN and DBLCLK), track double-clicks, provisional names/This PC/optimistic loading, captured releases outside the bar and selection isolation in a private offscreen window with substituted pointer/focus APIs. Filesystem scope checks use synthetic identities without accessing assumed drive letters/shares; ordinary attachment tests run without a scope override. Native-focus guard and rejection checks always exercise the enabled policy.
- Filesystem names from PIDLs without label/property providers, progressive rows before a blocked virtual-name resolver, identity-based command construction, cached metadata projection, and cancellation across navigation.
- Optional overlay services remain uninitialized until the first content submission; visible icon requests can start with the first names. The standalone GPU test prints cold and next-device setup times; these are component measurements, not Explorer tab latency.
- Synthetic Shell icon paths block individual providers while real HICON/WIC conversion, dispatch and GPU uploads remain active. Checks cover peer progress, associations despite a fully blocked extraction pool, other tabs, current-viewport priority, stale queue cancellation, navigation reuse, one retry for transient empty responses, a permanent-failure retry bound, and asynchronous pool retirement. Real read-only Windows EXEs are profiled with an empty mod cache and uncontrolled Shell/OS caches. GPU readback verifies association pixels until the per-file icon replaces them, batched uploads, and progress during structural animation.
- Synthetic property paths delay one row or volume while the real worker dispatch and UI merge paths run. Other rows complete from the same batch, volumes publish individually, and watch/reclamation/other-tab work progress. Checks cover distinct private pool handles, final completion followed by a late partial result, and callback retirement.
- Production `AttachView` and `OverlayProc` together: initial filename bounds without native columns, lifecycle hooks before first content, nested graphics messages, host-region reset on activation, temporary zero-size host layout, native/GPU mode changes, namespace enumeration while the native model remains empty and the maintenance timer is disabled, and This PC to the temporary fixture's filesystem root. Shell-view COM responses are substituted; the renderer and filesystem work are real.

## Diagnostic tools (not regressions)

`native-tab-command-trace.wh.cpp` is a temporary Windhawk diagnostic, not a
regression test. Enable its debug logging, use the native **Open in new tab**
menu item once and middle-click a folder once, then save the `[TabTrace]` lines
and disable it. It records command initialization/execution, browser flags,
tab creation and module-offset stacks while passing native arguments and return
values through unchanged. It does not log folder names or PIDL contents.

The optional `inspect-crash-dump.py <dump> [matching-DLL-directory]` helper uses
Python 3's standard library. Python is not needed for the build or tests.

## Startup and tabs

`--new-tabs` checks hidden first-content preparation, cached activation through
real Windows tab show/reorder events, independent input-free startup wakes,
native fallback and preservation of navigation-pane bounds during native
create/layout transactions. Fixtures use private windows/files and substituted
focus; they do not establish live Explorer presentation timing.

## Expandable folders (inline dirs)

The `inline-dirs-*` entries use private fixture trees, the production names and
tree lanes and, for `inline-dirs-live-*`, a real offscreen ExplorerBrowser.
Large-folder entries (`inline-dirs-live-provider-sort`, `-sort-timing`, ...)
read `WinSxS\Manifests` or `servicing\Packages`, found through
`FOLDERID_Windows`, read-only.

- `inline-dirs-live-worker-start-failure`: after the tab's background stops
  (`TabBackground::Stop`, as a failed worker does), expanding a folder starts
  no lane; the folder stays closed (no node, busy indicator or turned
  chevron) and the mod's view stays on.
- `inline-dirs-live-unshown-rename`: a rename inside a folder that is not
  expanded (the Shell's own report) does no rename work on the UI thread: no
  disk check of the names and no row-rename record; the expanded folder stays.
- `inline-dirs-live-caret-anchor`, `-sort-reveal-caret`, `-reexpand-selection`:
  arrow/branch presses move the current item and anchor without selecting (as
  in Dolphin); the re-sort reveal follows the current item; selection inside a
  collapsed folder returns on re-expand.
- `inline-dirs-live-sort-timing` (QuietCpu): an expanded folder's provider sort
  costs at most 1.5x the same sort with the folder opened directly.
- `inline-dirs-grouped-heading-push`: headings pushed out of view by an
  expanding folder slide there and back, never fading in place.
- `inline-dirs-stripe-motion`, `-grouped`: while rows move no stripe stretches
  past its height and its neighbour (stripes repair, never accordion).
- `inline-dirs-collapse-first-frame`, `-grouped`: the first frame of a collapse
  matches the settled frame pixel for pixel (leaving rows keep stripes, lines,
  chevrons and detail columns). Ungrouped, the stripe backdrop stays still
  through the collapse where start and end stripes agree.
- `inline-dirs-live-header-sort-instant`: with item animations off a header sort
  re-orders expanded folders without motion; Explorer's sort command animates.

## Archives and namespace folders inline (1.1.26)

Private fixtures only: a stored `.zip` written by the test and a private
library saved in the fixture folder.

- `inline-dirs-live-ns-archive`: an expanded archive lists exactly what the
  Shell's own enumeration lists; its folder nests; items keep their Shell
  identity; its branch line answers hover; a change made inside it through the
  Shell lists it again; it matches the archive opened directly.
- `inline-dirs-live-ns-same-item-twice`: the same folder in the open folder and
  inside a library expands, turns its arrow, loads and keeps its selection
  independently in each place.
- `inline-dirs-live-ns-drop-targets`: Explorer's drop targets answer the same
  for an archive at the top level, inside an expanded folder and through an
  item inside the expanded archive.
- `inline-dirs-live-ns-timing` (QuietCpu): expanding an archive costs at most
  1.5x opening it directly.
- `theme-branch-lines`: `DrawInlineTreeBranch` normal, `:hover` and
  `:selected` width, color, opacity and pattern from read-back pixels at
  96/144/192 DPI and LTR/RTL; a state turned off draws nothing while the
  others draw; built-in look without a theme and in high contrast.

## Miller columns (1.1.29)

- `miller-columns-reflow`: real window resizes (USER's WM_SIZE to the overlay)
  and zoom refit the strip, as auto fit refits Details: the last column fills
  the reported client area, earlier columns share one width, the horizontal
  scroll stays within the strip, and zooming in widens the columns.
- `miller-first-column-motion`: a first-column change (a real Shell delete,
  then the mod's refresh) animates its rows by painting, never with the
  whole-client compositor row scene, which hid the later columns while it ran.
  A control checks that the same motion composes without Miller columns.
- `miller-parity-order`: a later column lists its folder's items in Explorer's
  own order for that folder (its native view), as the folder opened directly.
- `miller-parity-arrangement`: a column's Sort by (Size, Date modified, Type,
  Name; both directions) orders it as the folder opened directly with
  Explorer's same sort, read when its view reports the enumeration done;
  folder placement follows Explorer (a multi-column sort keeps folders
  first). Group by groups that column only.
- `miller-parity-keyboard`: arrows, Shift ranges, Ctrl moves, Ctrl+Space,
  Home/End through the strip's key routing select, focus and open the same
  items in a later column as in the folder opened directly.
- `miller-parity-status-count`: the status bar's idle count is the focused
  column's (equal to Explorer's count of that folder); column 0 keeps Explorer's.
- `miller-parity-load-time` (QuietCpu): `WinSxS\Manifests` loads as a column
  within 100 ms of opening it directly (medians of three after a warm load).
- `miller-column-rows-from-lane`: a column's refill takes the mutable rows the
  tab's lane built (the same storage); the UI thread copies no row.
- `miller-stale-result-freed-off-thread`: a column listing replaced before it
  is received has its prepared rows released on the properties lane, not on
  the UI thread (a deleter records the releasing thread).
- `miller-menu-request`: right click and Shift+F10 in a later column reach
  Explorer's view; empty space builds Explorer's own menu for the column's
  folder at the pointer.
- `missing-symbols-dialog` (private desktop): hook symbols not found are listed
  by module and name in a dialog captioned with Windows' text for
  ERROR_PROC_NOT_FOUND, only with logging, closed on unload.
- `miller-cross-column-drop`: a drag started through the overlay's mouse route
  (the substituted drag loop hands the Shell's data object to the overlay's
  drop target, as OLE does) moves items between columns both ways, onto a
  column's empty space and onto a folder in another column; a release over
  the items' own column is a no-op.
- `miller-chevron-ink`, `inline-chevron-ink`: a themed selected-text color
  draws the selected folder's chevron (Miller and expandable folders), not an
  unselected one's (rendered pixels).
- `miller-switch-return-anchor`: leaving Miller columns, Details keeps the
  column's folder expanded and selects and reveals the item selected there.
- `miller-switch-selection-to-column`: entering Miller columns, an item
  selected inside an expanded folder moves to its column, which takes focus
  and shows it; a Details round trip keeps the path's columns.
- `miller-bar-room`: a column reserves bar room only while it scrolls (eased),
  and the rows end max(edge margin, inset) before the bar's track (DPI
  arithmetic at 96/144 DPI, margins 0/1/8).
- `miller-arrow-from-file`: Right enters the column already open after the
  focused one with the caret on a file, and stays put when none is open.
- `miller-column-shell-removal`: a later column drops a file deleted (real
  IFileOperation) or moved out of its folder, from the Shell's own reports
  only (flushed, never synthesized; no forced refresh).
- `miller-deleted-folder-column-closes`: alpha and sub are open as columns.
  sub becomes hidden and the folders are listed again: its column stays.
  sub is deleted on disk with no Shell report and the folders are listed
  again: its column closes and alpha no longer lists it.
- `miller-deleted-top-folder-column-closes`: alpha (in the open folder) and
  sub are open as columns. alpha is deleted on disk with no Shell report and
  the view is listed again: the columns of alpha and sub close.
- `inline-deleted-expanded-folder-forgotten`: Details; gamma and gamma\inner
  are expanded. gamma is deleted on disk with no Shell report and listed
  again: both expansions are forgotten. A new empty gamma shows closed, with
  none of the old rows.
- `miller-column-divider`: the `DrawMillerColumnDivider` theme element draws
  at the column edge and nothing at zero width (rendered pixels).
- `unfocused-selection-fill`: a selection keeps its fill and hue when the view
  loses focus, weaker where the theme's list item states draw it weaker.
- `miller-entrance-sequence`: at frozen instants through an entrance, the
  entering column never slides under its narrowing predecessor's edge, takes
  its bar room at once, and both end at rest together.
- `miller-regroup-transition`: grouping a later column (its menu choice,
  unsaved) starts a row/heading layout transition, as the open folder does.
- `miller-narrow-reveals-focus`: a real narrowing resize brings the focused
  column's end to the view's end; widening leaves the strip.
- `miller-touch-pan-strip`: a calibrated two-finger touch pan over a later
  column moves the strip from its own scroll, both ways, with no history swipe.
- `miller-unreadable-column`: a column whose folder denies listing (a real
  NTFS ACL) reports Windows' own listing error, not an empty folder; its
  readable neighbour keeps reporting success.
- `miller-new-column-folder`: a new column resolves to its folder before its
  listing arrives (commands, drops and menus address it at once).
- `miller-rename-open-column`: renaming an open column's folder, then a folder
  above it, in the column's rename box keeps all columns on the new paths.
- `miller-hit-during-entrance`: while a column enters and its predecessor
  narrows, points hit the column drawn under them (LTR and RTL).
- `miller-grouped-column-model`: a grouped later column's presentation model
  keeps its grouping after a Shell refresh refills the column.
- `miller-grouped-relist-keeps-motion`: a grouped column listed again with the
  same rows and groups starts no grouping motion; a real new item does.
- `miller-arrangement-saved`: a column's Sort by and Group by are saved in the
  folder's view state as Explorer saves them (Sort as binary data), on the
  names lane, not the window thread; a later column of the folder opens with
  them, and Group by (None) is saved too.
- `miller-arrangement-newest-choice-wins`: two choices for one folder (as two
  tabs make them) saved newest first: the older one, saved last, changes no
  value of the folder's saved sort or grouping; a newer choice still saves.
- `miller-arrangement-save-order`: quick choices in one column are saved in
  the order made; a choice made just before the tab closes is still saved.
- `miller-column-starts-layout-lane`: in a This PC tab, a column whose saved
  sort is Size starts the tab's layout lane and lists largest first.
- `miller-saved-grouping-without-sort`: a folder's saved grouping applies to
  its column when the saved sort is missing or is an unreadable string.
- `miller-column-hover-after-regroup`: with a presentation lane, a column's
  regrouping motion ends when the lane's does; hover in the column animates
  again and the column stops keeping frames running.
- `miller-column-parts-list-only`: each Miller column's part of the
  presentation model carries its own list fields, not the strip or header
  columns.
- `miller-sort-array-lifetime`: the column menu's sort array counts as a live
  callback object until its last release, so unload waits for it.
- `miller-column-prepared-listing`: a later column shares the tree lane's
  prepared rows and path index, holds exactly its folder's items at its depth,
  and follows a Shell rename.
- `miller-root-refresh-while-bound`: the open folder's refresh started while a
  later column is bound lists and captures the first column's own rows.
- `miller-repeated-report-keeps-motion`: a repeated Shell delete report keeps
  a column's running removal motion and ghost instead of restarting it.
- `miller-menu-namespace-root-part`: under This PC, the root folder's menu
  factory gives a column its own folder's part and leaves This PC's own
  requests unchanged.
- `miller-click-rename-latest-column`: slow second clicks in columns 1 and 2,
  the second before the first's wait ends; one timer wake renames the item
  of the second click, in its own column.
- `miller-click-rename-column`: a slow second click on the name of the
  selected item in a later column arms there, and the timer's wake renames
  that item.

Case-sensitive folders (1.1.35): a private fixture folder made
case-sensitive holds `REPORT` and `report`.
- `case-inline-expand-sibling`: expanding or collapsing one folder acts on it
  only, never on its case sibling.
- `case-inline-rename-back`: a case-only rename of an expanded folder and the
  rename back show the row and its items exactly; the sibling is unchanged.
- `case-open-exact-folder`: selecting `report` selects it in Explorer's own
  view, and a double-click navigates to it, not to `REPORT`.
- `case-miller-sibling-column`: opening each sibling in turn lists exactly
  its own items in the next column and keeps it selected in column 0 and in
  Explorer's view.
- `case-exact-parse-unlistable`: through a test provider that matches names
  without case, the exact parse gives the item spelled exactly so; when the
  provider cannot list its items, the parse fails with no item and no
  attributes, never the case sibling.
- `case-rename-report-keeps-sibling`: with `REPORT` expanded, the rename box
  renames `report` to `other`; when the Shell's own report of that rename
  arrives, `REPORT` keeps its row and its expansion and only one row is
  `other`. The rows are checked after every message, because the folder's
  re-list replaces a wrong row in the same drain.
- `case-rename-report-keeps-new-old-name`: the same, with a new `report`
  made before the report arrives; the settled folder lists `other`, `REPORT`
  and the new `report` once each.
- `case-native-selection-keeps-both`: with `report` and `REPORT` both
  selected and the caret on either one, Explorer's own view holds both and
  its caret is on the item spelled exactly so (read back through the Shell's
  items).
- `native-selection-exact-check-only-siblings`: a 40-item selection in a
  folder with no case siblings reaches Explorer's view whole without the
  exact-name check (its diagnostic line is captured); selecting `report`
  beside `REPORT` runs it.
- `case-miller-selection-leaves-with-item`: deleting the selected `report` in
  a later Miller column does not give its selection, caret or anchor to
  `REPORT` when the column lists again.
- `inline-bridge-refuses-partial`: a selection with an expanded folder's item
  deleted from disk (row not yet re-listed) makes the bridge report a failure
  for every interface, never leaving Explorer to answer with fewer items.
- `inline-rename-across-navigation`: a Rename queued before a navigation is
  dropped in the next folder; one queued there opens the editor.
- `inline-visibility-relist`: turning hidden items on or off (substituted
  Shell setting) lists expanded folders again under the new policy.
- `inline-renamed-archive-relist`: an expanded zip renamed in its rename box
  lists what the Shell lists for the new name.
- `inline-double-click-pairing`: a double-click whose clicks land on two
  different expanded subfolders opens neither; the second is selected.
- `folder-new-menu-lifetime`: the New menu wrapper counts as a live callback
  object until released.
- `folder-new-menu-classic-popups`: a folder's item menu with New (the
  folder item's own menu and the Shell's New menu), filled as the classic
  menu. The host's WM_INITMENUPOPUP for the main menu leaves it unchanged;
  for New's popup, New's entries fill it.
- `miller-refresh-key-repaints`: on a live Miller strip, F5 and Ctrl+R through
  the view's window procedure list the folder and every column's folder
  again and mark the whole client area for drawing (as window activation
  does).
- `miller-show-more-options-items`: after a later column's menu request has
  ended (nothing bound, as for "Show more options"), the view's item source
  (`DefViewGetItemsHook`) gives that column's selection and menu, and
  `ItemMenuFolder` gives the folder selected in a later column.
- `renamed-row-opens-new-name`: Enter right after a rename, before Explorer's
  view has handled it, opens the new name (never the view's focused old item).
- `library-inline-changes`: a folder expanded from a library follows the Shell's
  rename, new item, move and delete reports (matching the Shell's listing),
  and its children's Type and Date modified match the Shell's values.
- `library-miller-changes`: a Miller column opened from a library follows the
  same reports.
- `this-pc-expanded-changes`: folders expanded from This PC down to the fixture
  follow a rename and a delete (seen by the mod's own watch; the Shell sends
  This PC no report for a folder in the user's profile) and stay expanded through the drive's update;
  changes by another program show, and a folder above can still be renamed.
- `folder-new-menu-from-this-pc`, `folder-new-menu-from-drive`,
  `folder-new-menu-miller-column`: with a folder's item menu open, New's
  availability and item list are that folder's (also on a thread-pool
  thread), the command bar's New is not changed, and both end with the menu.
  Windows' two functions are replaced by recorders; the real Windows 11 menu
  is checked by hand.
- `tree-watch-every-change`, `tree-watch-unreported`: real file changes ten
  levels down, in another branch and between them (made, renamed, deleted,
  moved, replaced, grown, 1,500 at once, a parent renamed or deleted); after
  each, every expanded folder shows what the disk holds. The second ends the
  tab's subscription to Windows' reports first.
- `tree-watch-shell-operations`: the same through the Shell (New, rename,
  move, delete to the Recycle Bin).
- `tree-watch-junction`: folders expanded through a junction follow the disk.
- `tree-watch-miller`: each Miller column shows what its folder holds without
  Windows' reports; the column of a deleted folder closes.
- `group-layout-sorts-*` (one for each grouping): in a list longer than its
  window, with folders expanded three levels deep, every sort in both
  directions, then saves, new and deleted files. The order is checked against
  the disk. Each row is drawn where it is hit, no two on one line. Each row on
  screen moves from where it was until it is out of view, and no row from out of
  view starts inside it.
- `group-layout-edits-*`: the same checks after renames in the rename box (a
  file, only its case, an expanded folder), renames by another program, a file
  written again as Notepad does, and one replaced by a save.
- `group-layout-extension-case`: `.TXT` and `.txt` are one group each.
- `group-layout-miller-sort`: the same motion checks for a later Miller column,
  grouped and not.
- `deletion-place-inline`, `deletion-place-inline-grouped`,
  `deletion-place-miller`: after a real deletion of the current item in an
  expanded folder or a later Miller column, Up and Down go to the items beside
  it: one, several, the first, last or only item, the folder around it, with
  later changes around the place and after the item is back.
- `viewport-layout-<window height>-<zoom>-<down|up>`: the sorts and groupings
  of `group-layout-sorts-*` in windows 200, 420, 700 and 3600 px high at zoom
  20, 32 and 96, frame by frame on a held clock, with and without a current
  item. No row on screen jumps when a listing arrives during the motion, races
  through the view in one frame, vanishes or appears in its middle. Each size
  has a third of the groupings, with every sort.
- `scroll-sweep-<window height>-<zoom>[-<grouping>]`: one mouse-wheel notch
  to the mod's window procedure each 100 ms, down to the end of the list and
  back three times, while other programs save, rename and delete files in view
  and make new ones in the open and an expanded folder. Frame by frame on a
  held clock, no row jumps, vanishes or appears in the middle of the view.
- `scroll-sweep-zoom-420-32[-modified]`: the same sweep with one Ctrl+wheel
  detent, in or out, before each change, so the listings land while the zoom
  runs. No row jumps when a listing arrives during the zoom.
- `row-travel-view-edge`: a row motion that ends exactly at an edge of the
  view keeps its way while the list scrolls by fractions of a pixel.
- `zoom-while-rows-move`: two Ctrl+wheel notches while rows still move after
  a deletion; no row jumps when the zoom starts.
- `scroll-list-shrinks-details`, `-miller`: another program deletes the last
  files during a smooth scroll to the end; the scroll goes to the new end,
  never past it and never backward.
- `expand-many-items`: a folder of 90 items expanded near the top of the view.
  No two rows in view are drawn at the same place during the motion.
- `grid-layout-<width>-<height>-<icon size>-<down|up>`: the `viewport-layout-*`
  sorts and groupings in Explorer's icon views (Small, Medium, Large and Extra
  large icons, Tiles, Content), set through its own view, at several window
  sizes. Items move in both directions frame by frame without jumps, and they
  are drawn where they are hit.
- `grid-sweep-*`: the `scroll-sweep-*` wheel sweep with outside changes, in the
  icon views.
- `miller-sweep-<width>-<height>-<grouping>`: three long Miller columns on a
  strip wider than the window. The wheel goes up and down each column and
  Shift+wheel moves the strip to its ends and back, while the sort changes and
  other programs change files in the columns. No row or column jumps.
- `miller-chain-<width>-<height>`: Miller columns four deep, each with its own
  random events (one seed per entry): the wheel over any column and along the
  strip, the column's own Sort by and Group by, files saved, renamed, deleted
  and made, another folder chosen in a parent column, and an open folder
  renamed, deleted and made again. After each event the chain is whole: each
  column lists a folder on disk, inside the folder of the column before it,
  which shows it, and lists exactly what the folder holds. No row or column
  jumps.
- Concurrent changes, in `scroll-sweep-*`, `grid-sweep-*`, `miller-sweep-*`
  and `miller-chain-*`: three more programs, each on its own thread, change
  the shown folders at the same time: a writer (new files, bursts of them,
  saves, renames), a deleter and an undo that puts deleted files back, last
  first, as Ctrl+Z does. A delete moves the file to a private bin on the same
  volume, as the Recycle Bin does; the user's Recycle Bin is not touched. They
  go at random moments, also while the mod handles another change. They touch
  only their own files (`zz-*`). Every 8 events and at the end they stop, and
  each list, expanded folder and column must list exactly what its folder
  holds: no stale and no missing item. The writer also moves, copies, makes
  folders with files and deletes its folders, and half its new names sort
  before the fixture's (0zz-*), so rows shift under the view.
- `target-return`, `target-show-in-folder`, `target-miller-details`: the
  user's item of interest while the other programs change the tree. Back/Up
  into a folder with expanded folders selects and shows the folder the user
  came from; Show in folder (Explorer's view selects the item with
  SVSI_ENSUREVISIBLE, as SHOpenFolderAndSelectItems does on an open window,
  also inside an expanded folder, which Explorer opens) selects and scrolls
  to it; deep Miller columns to Details and back keep and show the column's
  item. After every message only that item (or a folder on its way) is
  selected; at the end it is selected alone and in view.
- `miller-touch-divider-two-fingers`: two touch fingers, the first on a Miller
  divider or in its edge band, pan and never resize; a drag the first finger
  started is undone when the second lands.
- `view-paint-done-native`: a real Explorer view still raises its paint event
  (`DISPID_VIEWPAINTDONE`, 211) to its listeners. Fails if Windows stops
  sending it or renumbers it; the command bar waits for this event.
- `view-paint-done-delivered`: the list sends that event for its hidden view
  to a listener connected like the command bar's, once per view window, also
  before the mod's own event connection exists; a stale message sends nothing.
- `scroll-smoothing-separate`: a smoothed scroll is moving at 90 ms and done
  by 181 ms, while a UI transition from the same instant is still running.
- `miller-zip-column-drop`: a file dropped onto an archive's column lands in the
  archive with the same contents as Explorer's own drop onto an identical
  archive, shows in the column, and an item dragged out lands with its data.
- `inline-dirs-live-final-before-provisional`: an expanded folder's own two
  results (provisional rows and provider order) delivered final-first; the
  late provisional rows never replace the final order.
- `new-item-folder-menu` (and `-nested`) also repopulate the menu for its
  default command only: that population cannot run the earlier New.
- `icon-image-broadcast-recovery`: Shell UPDATEIMAGE broadcasts (production
  queue and coalesced flush) cancel first icon loads held in a gated slow
  provider; after the broadcasts stop, every visible icon must finish.
- `list-thumbnail-item-invalidation`: an item update invalidates the tagged
  `@32|path` list thumbnail and the bare 32px icon record.
- `empty-image-list-icon-fallback`: a transparent entry in this process's
  image list; the worker keeps the visible SHGetFileInfoW icon.
- `transparent-factory-image-fallback`: an image-factory bitmap with no
  visible pixel is a failure, for thumbnails and icons.
- `folder-preview-artwork`: a private folder with a red bitmap shows red in
  its preview; an empty folder and the icons-only setting show none.
- `icons-only-keeps-thumbnail-apart`: an icon file whose provider has its own
  (red) thumbnail: after the thumbnail is shown, icons only shows visible
  artwork that is not the thumbnail, and thumbnails on again show the
  thumbnail, through the real icon worker.
- `icons-only-setting-requests-icon`: a shown item with its own (red)
  thumbnail: Explorer's "Always show icons" change, delivered as the
  view's settings message, alone replaces the thumbnail with the icon. No
  test request is made after the change.
- `long-path-listing`: in a real ExplorerBrowser (not long-path aware), a
  folder past MAX_PATH under an open folder within it lists as an expanded
  folder and a Miller column, and as the open folder (Shell short and
  `\\?\` spellings); an open folder past MAX_PATH in every spelling lists.
- `long-path-changes`: in an expanded folder past MAX_PATH, `DiskSpellingOf`
  and the type name read; an item made, renamed and deleted, with the
  Shell's own reports (short 8.3 paths), shows, changes and leaves.
- `new-item-at-top-shows`: at scroll 0 in a scrollable real folder, an item
  made with the Shell's own SHCNE_CREATE report that sorts first shows as
  row 0; the view stays at its top (PR #67).
- `miller-slide-kept-on-second-open`: held clock; a column still sliding in
  when a folder in it opens as the next column keeps its slide and shows
  beside its predecessor's moving edge.
- `miller-right-after-late-listing`: Right enters a column before its listing
  arrives; after the listing, Right selects its first row and opens that
  folder as the next column.
- `this-pc-mapped-drive-group`: This PC grouped by Type, the synthetic Z:
  volume (substituted drive type): fixed under shell32's Devices and drives
  caption, DRIVE_REMOTE under Network locations and back; a drive with no
  root that the Shell does not describe as a network drive stays (PR #69).
- `divider-double-click-fits-one-column`: live Details, real mouse messages on
  the divider after Type: only Type changes width, and shows its caption and
  visible values whole (DirectWrite layouts in the view's formats).
- `divider-double-click-counts-hidden-names`: a long name far below the
  visible rows widens Name past its on-screen names (quick estimate: at least
  half of that name's extra DirectWrite width).
- `miller-item-tip-in-later-column`: real mouse move and hover messages on a
  file in the second Miller column, and the tooltip result message, through
  `OverlayProc`: the tooltip is shown for that file.
- `miller-divider-drag-resizes`: real press, move and release messages on the
  divider after Miller column 0: that column widens by the distance dragged
  and column 1 moves with it.
- `miller-divider-double-click-fits`: a real double-click on that divider
  animates column 0 from its old width to a width that holds its longest name
  (DirectWrite width in the view's text format).
- `miller-open-folder-shrinks-beside-selection`: real clicks in Miller column 0
  with alpha open: selecting zeta.txt shrinks alpha's highlight on the
  emphasized curve (checked at half time against `SharedAxis::Ease`);
  selecting alpha again grows it back.
- `miller-column-waits-for-listing`: with three columns open, choosing gamma
  in column 1 before its listing is applied keeps two columns, the strip's
  width and column 1's divider; once it lists, gamma opens with its rows.
- `icons-only-option`: the substituted icons-only setting turns off file
  thumbnails and folder previews in grid, list and drag keys.
- `folder-preview-item-overflow`: in a live Tiles view (folder sizes and
  previews both shown), a file made inside each of more folders than the
  item queue holds, each reported by the Shell, marks every folder's preview
  stale when the burst is flushed.
- `shell-hint-stream-flushes`: Shell item reports that keep arriving after
  the first one (the overlay's idle timer stopped) do not move the batch's
  deadline: the flush at the first report's window handles the batch.
- `view-steps-from-explorer-view`: after going away and back (the folder's
  cached view pins its mode, as in Explorer once content shows), two view
  steps in a row from Details reach Content, not Tiles twice.
- `zoom-minimum-edge-band`: with "Zoom smoothly", a touchpad pinch
  (DirectManipulation statuses as gesture bounds) that arrives at the
  smallest size stops there; a new pinch from it further in bounces (the
  size stays); pinching back out ends the bounce, then the size grows.
- `zoom-maximum-edge-band`: the same at the largest list size (96) in
  Details: a new pinch from it further out grows the view a little.
- `zoom-wheel-edge-pulse`: Ctrl+wheel through the overlay's wheel handler in
  Details: the detent that reaches 24 or 96 stops; the next detent past it
  adds one pulse (shrink at 24, grow at 96), holds no band, keeps the size.
- `view-step-wheel-content-pulse`: with "Change the view", Ctrl+wheel further
  in at Content pulses and leaves Explorer's view at Content.
- `view-step-edge-pulse-target`: a wheel pulse plays once on the composition
  root and ends at rest; a pulse not yet shown when its root goes away is
  not played on a later root.
- `folder-preview-refresh`: a change inside one folder marks only its
  preview stale, coalesced, without a details re-query; overflow marks all.
- `miller-new-target`: Explorer's own New menu, with the window folder as
  input, creates its item in the focused Miller column's folder. Column 0 and
  other folders are not changed.
- `miller-new-column-menu`: while a column's context menu is open, New, the
  view folder and a worker thread use that column's folder. After the menu
  closes, they use the focused column again.
- `miller-column-menu-window`: Windows 11's menu returns from its presenter
  while still shown (a stand-in presenter shows a real popup of the frame).
  The view gives the column's folder while that window is visible; after
  Escape hides it, another popup of the frame (a dialog) gets the view's own.
- `miller-new-command-bar`: the command bar hook records the adapter. Each
  column focus change makes one navigation call with that column's folder.
- `miller-new-rename-first-column-listing`: with This PC as column 0 (a
  read-only Shell probe), the rename box in the drive's column stays open
  when This PC is listed again with other groups.
- `miller-new-item-takes-column`: a file is selected in column 2. Explorer's
  own New > Folder of column 0's view makes a folder. Column 0 becomes the
  column in use and column 2 lets its selection go. Shift+Delete through the
  real key route deletes the new folder, not the file in column 2.
- `miller-file-command-selections-disagree`: column 2 is in use with a file
  selected, and Explorer's view selects another item (its own SelectItem).
  Shift+Delete deletes neither item. When Explorer's view lets its item go,
  the same key deletes the column's file.
- `inline-file-command-same-count-other-items`: with expanded folders, the
  selection is zeta.txt and alpha\a.txt, and Explorer's view selects gamma
  (the same count of open-folder items, other items). Shift+Delete deletes
  nothing. When the view selects zeta.txt again, the same key deletes the
  selection and keeps gamma.
- `miller-column-menu-keeps-first-arrangement`: while a later column's menu
  is built, the mod does not read the view's grouping or sort, and This PC
  keeps its grouping.
- `miller-copy-as-path`: Ctrl+Shift+C in column 0 and column 1 puts the
  selected path on the clipboard. Ctrl+Shift+X is not a file key.
- `case-deleted-expanded-beside-sibling`: in a case-sensitive fixture, the
  expanded `report` is deleted with only a refresh to see it: it is forgotten
  although `REPORT` is still listed.
- `case-sibling-seen-after-rename`: in a case-sensitive fixture, `other` is
  renamed to `REPORT` beside `report` in the rename box; before any relist the
  case-sibling check sees `REPORT` (expectation read from the rows).
- `case-new-record-keeps-its-folder`: the New record published for `REPORT`
  answers for `REPORT` and not for its case sibling `report`.
- `miller-selection-query-focused-column`: `InlineSelectionViewOwner` asked
  inside column 0's binding with column 1 focused answers for column 1; and
  inside column 1's binding with column 0 focused, for column 0.
- `icon-only-request-not-repeated`: an `.exe` (one record for icon and
  thumbnail) shows its thumbnail from the fake provider, then icons only is
  set: asking for the icon twice before it arrives keeps one request.
- `miller-column-menu-window` (extended): after Escape, a classic menu window
  (`#32768`) shown on the thread gets the view's own folder, not the column's.
- `inline-dirs-live-unchanged-relist`: a return to the window lists the folder and its expanded folders again; with nothing changed, the tree keeps its rows (no rebuild, same order, no motion).
- `inline-dirs-live-presentation-names`: with expanded folders, every presentation capture carries the names of all presented rows (expanded folders' rows included), in order, also after a relist.
- `inline-dirs-live-branch-returns`: a branch line pressed 200 rows inside a long expanded folder collapses it and scrolls so the folder's row is where the pressed row was.
- `zoom-wheel-edge-pulse` (extended): further Ctrl+wheel detents while the limit bounce runs keep it running; none restarts it.
- `network-share-opens` (focused): on `\\localhost`, clicking a share selects it in Explorer's view and a double-click opens it. Needs a share on the machine; with none it checks nothing.
- `drive-bars` (extended): a drive with a long label below the view still sets the bars' start, so scrolling it into view does not move them.
- `inline-dirs-live-final-order-mid-entrance`: a folder's final order arriving while its children slide in makes them unfold again from the folder, not slide from old positions.
- `marquee-selection` (extended): with focus on the Explorer window itself, typed characters reach the list and select the row whose name is typed.
- `unlisted-native-selection`: a real file listed by the mod but not yet by Explorer's view (no change report pumped) is selected in both after a click: the view re-lists once and the selection is applied when it reports done.

## View events without a subscription (1.1.41)

- `com-view-mode-change-unsubscribed`: with no view-event subscription, a
  view change made through `IFolderView2` (as the command bar does) still
  reaches the GPU layout through the Explorer sort change observed with it.

## Cancelled classic column menus (1.1.41)

- `miller-column-classic-direct`: the classic menu is shown directly by
  CDefView's popup step (a real TrackPopupMenuEx menu, cancelled); the
  column's menu ends, and neither the view nor a later classic menu gets
  the column's folder.
- `miller-column-classic-more-options`: the same after Windows 11's column
  menu hands over to its classic menu (Show more options).

## Commands keep to the set they were opened for (1.1.41)

- `large-selection-silent-replacement`: a 70-item selection replaced by
  another 70 items while its worker resolves it is not imported; it is
  marked for a fresh look.
- `select-all-same-count-replacement`: the list shows a.txt and c.txt while
  Explorer's view still lists a.txt and b.txt; Ctrl+A (Explorer's accelerator
  selecting all its items) does not leave c.txt confirmed as selected.
- `inline-dirs-live-rename-selection-changed`: a set rename whose selection
  changed (keeping the edited row) renames nothing; the classic menu's
  Rename after the selection changed under the open menu opens no editor.

## Commands and drags take the shown selection (1.1.41)

- `unlisted-selection-target`: while Explorer's view has not listed the
  clicked file, Shift+Delete (from the list and from Explorer's focused
  list) and the drag data object take the clicked file, never the one the
  view still holds.
- `keyboard-menu-keeps-selection`: after Ctrl+Down leaves the caret on an
  unselected row, the menu key opens the selection's menu and keeps the
  selection; with nothing selected it opens the folder's menu and selects
  nothing.
- `external-selection-change-target`: Explorer's view selects another file
  itself and Shift+Delete arrives before the list shows it; nothing is
  deleted, a drag then carries nothing, and a later Shift+Delete deletes
  the shown file.
- `queued-command-reduced-selection`: a Delete queued during a 66-item
  preparation is dropped when one item is not in Explorer's view; no file
  is deleted.

## 1.1.41 Miller column motion, chevron square and dividers

- `miller-held-replacement-shared-axis`: choosing another folder in column 1
  while its listing is pending; the old column leaves along Y away from it,
  the new one comes in along Y once it lists (from below for a folder further
  down, from above for one further up), never across.
- `miller-held-replacement-keeps-scroll`: a strip wider than the view,
  scrolled to its end; the horizontal scroll and its target stay put while
  the new column is held and when it arrives.
- `miller-open-folder-square-margin`: 24 px side margins. Corner rounding 0:
  the open folder's square starts on its chevron and ends at the selected
  row's own edge (both measured). Rounding 4: it ends at the column end less
  the margin (pixels of the view's own paint).
- `miller-open-folder-clear-of-name`: the open folder's square ends short of a
  long name's last drawn pixel and still covers the chevron; a short name keeps
  the whole square (12 px side margins, square corners, LTR and RTL, with
  filename-only selection on and off).
- `miller-last-column-divider`: the settled last column has no divider; Left
  in the first column closes the others and the first column widens: its
  divider shows from the first frame of that width animation and is gone
  once it settles.

## 1.1.41 Opaque folder previews

- `opaque-folder-preview-replaced`: the Shell's own art for a private folder,
  flattened onto black as the thumbnail cache returns it above the jumbo size,
  is replaced by the transparent jumbo-size art; square art at both sizes
  stays large; art at the jumbo size or transparent art fetches nothing else.
- `inline-dirs-live-failed-item-drop`: in an expanded folder, a drag over a
  plain file is still offered to the folder; over a corrupt shortcut (its
  handler fails with E_FAIL) the effect is none (audit 1.1.40 #25).

## 1.1.41 Case siblings (audit 1.1.40 #1, #21, #23)

- `case-mixed-parents-keep-each-file`: `same.txt` selected in both expanded
  `REPORT` and `report`; the selection's data object lists each file in its
  own folder (its CF_HDROP list; the Shell's item-array reader folds case
  itself and is not used).
- `case-verifier-tells-siblings-apart`: with `REPORT` selected in Explorer's
  view, the selection check accepts `REPORT` and refuses `report`.
- `case-prepared-selection-exact`: a selection prepared for `report` does not
  match the selected `REPORT` once `report` is gone.
- `case-cut-dims-only-itself`: a Cut of `report` read through the mod's
  clipboard reader (substituted clipboard) marks `report` as cut and not
  `REPORT`; the same path with its folders typed in other case still marks
  `report`.

## 1.1.41 Touch Miller divider

Contacts are the window's own WM_POINTER messages; `TouchFixture::contacts`
answers Windows' pointer queries for them from a packet calibrated on a
private digitizer.

- `miller-touch-divider-edge-band`: sideways from column 0's scroll bar thumb
  or from just inside the next column resizes column 0 from the press point;
  down the thumb scrolls column 0 and keeps its width; sideways from well
  inside the next column leaves the width alone.
- `miller-touch-divider-contact`: a contact area covering the divider grabs
  it on the press and the drag follows the finger; two taps there fit the
  column. Uses pointer id 0 (an id, not "no pointer").
- `miller-divider-minimum-width`: a mouse drag of the divider far toward its
  column stops at half the column's unsized (shared) width; the column then
  widens again by the distance dragged.
- `miller-fit-keeps-storage-bars`: This PC in List (live, read-only), its
  fixture drive opened as column 1; fitting column 0 shows the drives'
  storage bars; narrowing it to its minimum hides them.

## 1.1.41 Selection identities off Explorer's thread (audit 1.1.40 #14)

Tests wait for the identity lane with `AwaitSelectionIdentities` (the mod's
own pending state, pumped as Explorer's loop does).

- `inline-identities-follow-relist`: a selected file replaced at the same path
  with another size, its folder listed again: the selection's Shell ID
  carries the new size (`SHGetDataFromIDList`).
- `inline-drag-waits-for-identities`: pressing and dragging an unselected
  item in an expanded folder looks nothing up on the UI thread; the drag
  starts when the lane answers while the button is held, and not at all once
  it was released.

## Point to select (1.1.41)

- `single-click-hover`: in single-click mode a mouse rest (`WM_MOUSEHOVER`)
  selects the hovered item with item tips off; with Ctrl or Shift held, or
  in double-click mode, the selection stays. Replaces the 1.1.5 check that a
  rest never selects.
- `hover-armed-once`: the rest is armed once (`TrackMouseEvent` substituted
  with a private record, `TME_QUERY` included): four moves arm it once; it is
  armed again after it fired and after a cancel such as the click-settings
  change makes. For item tips and single-click select.
- `miller-rest-opens-column`: in Miller columns a move alone selects nothing;
  a rest on a folder selects it and opens its column, as an arrow key does.

## Item gap variables (1.1.41)

- `option-effects-item-gap`: two neighbouring selected rows at 96 and 192 DPI,
  Compact view off and on (Explorer's setting substituted). The unpainted
  scanlines between them equal the built-in gap (4 px scaled; 0 in Compact)
  and `view-item-gap` / `view-item-gap-compact` scaled with MulDiv. Each
  variable leaves the other mode's gap alone.
- `option-effects-item-gap-content`: a 400 px gap in Details, Compact,
  large and small icons and tiles at 96 and 192 DPI, with item checkboxes:
  what the selected item draws (read from the frame with an invisible
  highlight) does not move, and the highlight still spans all of it.
- `theme-variables`: both read with or without `px`, limited to 0 to 400,
  and an invalid value is ignored without dropping its sibling.

## Right drag and updated items (1.1.41)

- `miller-right-drag`: a right press on an unselected item in the first and a
  later Miller column, moved past the drag distance, starts the Shell drag of
  that item alone. Below the distance nothing starts. Over the item itself, a
  sibling file and the folder's empty space, a right drag is offered by the
  folder (its menu) and a left drag is refused. The drag source continues
  while the right button is held, drops on its release and cancels on Esc or
  the left button. The menu itself is never opened.
- `updated-item-shows-new-size`: a listed empty file written to 3 MB, given an
  older modified date and the read-only attribute, then reported by the Shell
  (UPDATEITEM): the row shows Windows' own formatted size, the file's date and
  its attribute without a refresh of the folder.

## Wheel and zoom steps (1.1.41)

- `option-effects-wheel-lines`: one wheel notch in Details and medium icons
  at 96 and 144 DPI moves Windows' lines per notch (read from Windows) and
  one row of items, measured as the distance between two laid-out rows;
  `view-wheel-lines-list` / `-grid` at 2 and 0.5 move that many rows, and
  each leaves the other view kind alone.
- `theme-variables`: the wheel lines read fractions, are limited to 0.1 to
  100, and an invalid value is ignored without dropping its sibling.
- `option-effects-zoom`: a Ctrl+wheel notch scales the row by the smallest
  size's 2 px step (24 to 26 in lists, 16 to 18 in icon grids), never less
  than 2 px.
- `opaque-folder-preview-replaced`: a black-plated folder preview is restored
  exactly to the folder's art from the icon-only alpha; a square picture
  framed in another colour stays, and transparent art fetches nothing else.
- `ctrl-marquee-from-margin`: in a folder of 50 files, a marquee from the
  view's side margin, then Ctrl marquees from the margin dragged down and up,
  keep every earlier item; a marquee from the margin without Ctrl replaces
  the selection.
- `icon-restore-uploads-all`: a new device (first, or rebuilt on return from
  the native view) uploads every decoded visible icon in its first frame;
  ordinary frames keep their per-frame ceiling.
- `icon-caption-gap-zoomed`: art with an empty bottom quarter keeps Explorer's
  space over the caption when an icon grid zooms past Explorer's size, and
  stays centred at smaller sizes and in tiles, small icons and lists.
- `point-to-select-keeps-scroll`: a single-click-mode rest on a row cut by the
  view's edge selects it without scrolling; a plain selection still scrolls.
- `option-effects-wheel-lines` also checks Windows' 0 lines per notch (no
  scroll unless a theme sets the rows).
- `lane-pointer-follows-cursor`: while a navigation holds Explorer's thread,
  the presentation lane hovers the row under the cursor itself. It hides the
  hover under a covering window and outside the view, keeps it during a held
  button, and keeps a typing-hidden hover hidden until the cursor moves
  (private desktop, fixture cursor).
- `lane-pointer-handover`: Explorer's thread continues the lane's hover (row,
  slide and its start) when it catches up, on its first move after the
  navigation or at once with no pointer input waiting; never from its own
  row from before the navigation.
- `inline-dirs-details-follow-moved-row`: a details read held in flight (gated
  real property provider) while expanding a folder moves its row lands on its
  own file; every row's size and date match each folder read on its own.
- `inline-dirs-live-drop-target-relist`: a listing that arrives while the drop
  target switches (during the drop-description update) leaves the target and
  its highlight on the crossed item, not on the row that took its index.
- `inline-dirs-live-late-drag-new-press`: a drag waiting for a cold
  selection's identities does not start after its press is released and a
  new press lands on the same item.
- `theme-type-select` (offscreen): what the render scenes do not reach. The
  marker sits on its letters in left-to-right and right-to-left rows, a
  keystroke pop grows and settles, letters are white on a midtone blue accent,
  and the fill never shows past the outline on a black row.
- `theme-render-type-select-96-light`, `-144-dark`, `-native-rows` (120 DPI):
  through the [theme render harness](../design/theme-render-harness.md), a
  private Explorer view in the Impact font marks "ca" on a selected, a hovered
  and a plain row. In the frame Windows composes, each `DrawTypeSelect` value
  (fill, `background-color`, gradient, translucent fill, automatic and set text
  color, solid, dashed, dotted, `none` and transparent borders, automatic border
  color, rounded and pill corners, light and dark forms, the defaults) draws
  only its own colors and shape, and nothing outside the markers changes. The
  themed entries also judge the `FillSelectionRect` row backgrounds and every
  row's text color; the native-rows entry keeps the mod's own selection.
- `theme-render-checkboxes-96-light`, `-144-dark`, `-native-rows` (120 DPI):
  with Folder Options' item check boxes on, a checked (selected) and an
  unchecked (hovered) row show their boxes at rest, with the pointer on each box
  and while each is pressed (a press taken away commits nothing). Every
  `DrawSelectionCheckbox` value (each state's fill, state inheritance, the
  built-in look, `background-color`, translucent fill, gradient, solid, dashed,
  dotted, `none` and transparent borders, rounded, capped and 50% radii, light
  and dark forms) draws only its own colors and shape inside the box; checks
  read on the fill and stay inside the border. The themed entries also judge the
  selected, hovered and selected-and-hovered row backgrounds.
- `theme-checkbox-pixels` (offscreen): what the render scenes do not reach. In
  right-to-left layouts at 96 to 192 DPI a checkbox gradient keeps its physical
  direction, color alpha multiplies the reveal fade, warm paint reads no
  settings, and high contrast or no theme restores the built-in box.
- `theme-render-marquee-96-light`, `-144-dark`, `-native-rows` (120 DPI): a
  rectangle dragged from the empty view below the rows up into the middle row
  lies exactly where the pointer went; where it covers the empty view, every
  `DrawMarquee` value (the built-in rectangle, omitted properties, fill,
  `background-color`, translucent fill, gradient, solid, dashed, dotted,
  `none`, transparent and translucent borders, rounded and capped radii, light
  and dark forms) draws only its own colors and shape at the marquee opacity.
  The rows it reaches show the selected background beside it; the row it
  misses is unchanged.
- `theme-marquee` (offscreen): physical placement in right-to-left layouts at
  96 to 192 DPI, a zero-width drag's patterned border, color alpha, option
  opacity and release fade multiplied, caches and the native fallback.
- `theme-render-thumbnails-96-light`, `-144-dark`, `-native-rows` (120 DPI):
  two one-color PNGs drawn by Windows' own thumbnail provider in Large icons.
  Each `DrawThumbnail` value (square, built-in rounding and shadow, fixed and
  capped radii, full and half shadow, solid, dashed, dotted, `none`,
  transparent, accent and rounded borders, light and dark forms) keeps the
  artwork's place, shape and color, grows its border outward and changes
  nothing else. The selected image's name shows the selected background.
- `theme-thumbnail` (offscreen): radii as a percentage of the item height on
  wide, tall and thin artwork in right-to-left layouts at 96 to 192 DPI;
  association icons are untouched; high contrast restores the built-in look.
- `theme-render-column-header-96-light`, `-144-dark`: a private Details view.
  The header's column dividers and bottom rule (shared, per divider and by
  their flat names; the usual subtle opacity, opaque and 50%) are their width
  and color, the last one whole; zero opacity, a transparent color,
  `border-style="none"` and zero width hide them. Captions show a set color,
  the accent, light and dark forms exactly, and automatic ink reads at APCA
  75. Fixed and percentage font sizes size the caption; fixed and automatic
  heights move the rows by the header's growth. Nothing below the header
  changes.
- `theme-render-group-headings-96-light`, `-144-dark`: a private view grouped
  by name through Explorer's own view. Heading titles show a set color, the
  accent, light and dark forms exactly, and automatic ink reads; hovered, the
  heading shows the theme's hover background with its title readable on it.
  Font sizes size the title; heights move the rows under each heading.
- `theme-render-group-badge-96-light`, `-144-dark`: a group collapsed by a
  click on its chevron, two of its items selected through the native view.
  The chip is the built-in accent pill, or each `PaintGroupBadge` value
  (fills, gradient, borders and their patterns, radii, light and dark forms)
  with its count and check in automatic ink; nothing else changes.
- `theme-render-scrollbar-thumb-96-light`, `-144-dark`,
  `theme-render-scrollbar-track-96-light`, `-144-dark`: a long private list's
  vertical scrollbar at rest, with the cursor over its thumb, and with the
  thumb held. Each part shows its built-in shade per state, each state's own
  fill and inherited properties, and every `DrawScrollbar` value; the thumb
  widens when hovered and held, and nothing else changes.
- `theme-render-drive-bars-96-light`, `-144-dark` (read-only Shell probe):
  This PC in Tiles. Each drive's fill covers the used share Windows reports
  for it; the built-in track and fill, each `DrawDriveBar` part value,
  heights, `height="0px"`, the used-space scale and `background-origin`.
- `theme-render-tree-branches-96-light`, `-144-dark`: a private folder
  expanded with the Right key; its branch line at rest, under the cursor and
  with one of its items clicked. Built-in, per-state and every border value.
- `theme-render-miller-divider-96-light`, `-144-dark`: a folder's column
  opened in column view; the built-in rule and every border value.
- `theme-render-item-tip-96-light`, `-144-dark`: a resting cursor opens a
  file's tooltip (a layered window, captured with its alpha). The built-in
  shadow and corners, and every `RenderItemTip` fill, border, corner and
  shadow value, judged in the text-free margins. The tooltip shows briefly,
  topmost, on the desktop while the scene runs.
- `theme-render-swipe-indicator-96-light`, `-144-dark`: a two-finger swipe
  from a private digitizer held past the commit distance shows the Back
  indicator; every `DrawSwipeIndicator` fill and border value, then the
  contacts return and lift, so nothing navigates.
- `item-tip-typography` (offscreen): the tooltip follows the list font
  within its legibility bounds. Its shadow pixels moved to the render scene.
- `theme-render-appearance-options-96-light`, `-144-dark`: the Appearance,
  Selection and Hover options of the settings page (not theme values),
  changed live while a theme styles only the column header. Row height,
  stripe opacity, stripes off or at 0%, stripes below the last file, stripes
  and highlights sharing the corner rounding inside the side margins,
  selection color and opacity, hover opacity, font family and size (against
  DirectWrite's layout of the names) and the secondary text opacity.
  Also pill corners (-1). Stripes draw at half the stripe opacity option;
  the reason is unknown and it is kept so existing users see no change.
- `theme-render-appearance-text-96-light`, `-144-dark`: dotfiles dimmed and
  not, list thumbnails off and on (waiting for the image's own thumbnail
  record), the middle ellipsis in Details (off, grid only, always on) and
  aliased and smooth grayscale text.
- `theme-render-appearance-grid-96-light`, `-144-dark`: grid view's own
  corner rounding (0, 6px, pill) on a selected item, with the list's set to 0.
- `theme-scrollbar-thumb`, `theme-scrollbar-track` (offscreen): horizontal
  and right-to-left placement, merged definitions, gradient interpolation,
  percent radii, the dither cache, high contrast and device teardown.
- `theme-column-header`, `theme-group-heading`, `theme-group-badge`
  (offscreen): what the render scenes do not reach: automatic font sizes
  during zoom, headings growing to fit their font, the cached-text path,
  right-to-left badges, the badge's reveal fade, caches and the high-contrast
  fallback.
- `inline-dirs-live-paste-waits-for-copy` (Serial: clipboard): Ctrl+V pressed
  while a Ctrl+C on a cold inline selection waits pastes that copy.
- `inline-dirs-live-rename-waits-across-sort`: a waiting batch rename survives a
  re-sort and keeps the numbering order it was typed in.
- `inline-dirs-live-native-switch-waits`: switching to the native view with a
  cold child selection opens its folder there with the items selected.
- `inline-identities-lane-start-failure`: an identity lookup no lane can answer
  fails at once instead of leaving the selection waiting.
- `listing-burst-refreshes-facts`: a burst of item reports past the item
  queue still renews every visible row's listed size.
- `inline-relist-failure-keeps-rows`: an expanded folder whose relisting is
  denied keeps its rows.
- `inline-relist-takes-attributes`: a relisting where only an attribute changed
  updates the row.
- `miller-item-update`: an item report for a file in a Miller column renews
  its row's artwork.
- `shortcut-thumbnail-no-badge`: shortcut types (IsShortcut) get no type badge
  on their thumbnails.
- `library-location-rename-shortcut`: a shortcut shown in a private library
  renames by its identity; a batch rename inside the expanded library keeps
  .lnk.
- `miller-new-unresolved-column`: New for a column whose folder cannot be
  named creates nothing in another folder.
- `folder-preview-stale-across-modes`: a change inside a folder made in Details
  makes its cached preview stale for Large icons.
- `miller-new-column-menu` (extended): the record for other threads ends when
  the column menu closes.
- `paste-dropped-with-its-copy`, `paste-dropped-after-its-copy` (Serial:
  clipboard): Ctrl+C on a cold inline selection, another item clicked, Ctrl+V
  pressed before or after the items arrive. The Copy is dropped and Paste adds
  nothing; the next Copy makes it work again.
- `paste-waits-when-copy-waits-again` (Serial: clipboard): a waiting Copy whose
  items are listed again keeps its place before its Paste.
- `symbol-lookup-once-per-module`: each module's symbols are asked for in one
  lookup (recorded through `symbol-hook-fixture.h`).
- `symbol-view-settings-by-module`: the `CViewSettings` originals of shell32
  and windows.storage use separate slots.
- `new-menu-folder-outlives-tab`, `new-menu-folder-outlives-command`: a folder
  ID given to shell32's New is still allocated after the tab closes or the
  command returns.
- `folder-new-menu-not-in-unmanaged-views`, `folder-new-menu-not-in-explorer-view`:
  New is not added to folder menus outside the mod's view.
- `column-menu-released-with-tab`: a tab's end releases its column menu record.
- `held-item-menu-released-with-tab`: a tab's end runs the view's own menu
  cleanup when the view still holds the mod's item menu, and not otherwise.
- `missing-symbols-dialog-overtaken`: unload comes before the dialog has a
  window; the dialog closes itself and unload does not wait for the user.
- `unload-cancels-open-menu` (private desktop): a real menu open inside a mod
  callback is cancelled when unload drains the callbacks.
- `command-bar-module-released`: unload frees `Windows.UI.FileExplorer.dll`.
- `contrast-ink-channels`: colored inks meet their contrast, measured with all
  three channels.
- `miller-arrangement-saved-only-on-request`: opening, browsing, sorting the
  open folder and closing a strip write no saved view; a column's Sort by
  writes only that column's folder, and only the values README names.

- `horizontal-wheel-distance`, `horizontal-wheel-distance-144-rtl`: Shift+wheel
  and a tilt in Details move Windows' characters per notch, each as wide as a
  row is high, or the steps or px of `view-wheel-lines-horizontal`; a tilt
  follows the physical direction in RTL. The vertical setting and variables
  change nothing.
- `horizontal-wheel-smooth`: on a held clock, a sideways notch is where an
  equal vertical notch is; fast notches add up; smooth scrolling off jumps.
- `horizontal-wheel-over-bar`: the wheel over the horizontal bar scrolls
  sideways, over the rows vertically, and with Ctrl it zooms (LTR and RTL).
- `horizontal-wheel-miller`: the same inputs move the Miller strip with easing.

## 1.2.4 Touch zoom and folder previews

- `touch-zoom-short-grid`: a direct-touch pinch in empty space below three
  grid items (grouped and ungrouped) repacks the grid; the scroll stays at 0
  and every item's presented pose stays inside the viewport.
- `padded-folder-preview-replaced`: the Shell's 256 px art for a private
  folder, centred on a 768 px canvas as the Shell serves it above its cached
  size, is replaced by the folder's icon-only art at 768 px; art filling its
  canvas and a smaller unpadded bitmap fetch nothing.
- `miller-zoom-lays-out-every-column`: a later Miller column grouped by type,
  zoomed by Ctrl+wheel's animated path and by a direct pinch over column 0.
  Its groups hold their rows at the new height (no group starts over the
  previous one's rows, the list is as tall as its last row) and the centre of
  every visible row hit-tests to that row.
- `miller-heading-change-lays-out-every-column`: the same grouped later
  column after a theme's `PaintGroupHeading` height (the theme settings
  message) and after high contrast drops that style (the queued system color
  change). Each group moves by exactly its share of the heading difference
  (group i by i differences, its end by i+1), and the same checks hold.
