# Building and testing

`--new-tabs` checks hidden first-content preparation, cached activation through
real Windows tab show/reorder events, independent input-free startup wakes,
native fallback and preservation of navigation-pane bounds during native
create/layout transactions. Fixtures use private windows/files and substituted
focus; they do not establish live Explorer presentation timing.

Requires Windows 11 x64 and a Windhawk installation containing its bundled
Compiler and matching x64/ARM64 Engine import libraries. No Python, Codex runtime, fixed drive
letter or user-specific folder is required by the build or regression scripts.

## Release command

Run `build.bat` from the repository, or invoke it by its full path from any
working directory. It selects the newest numbered working source; if none
exists it copies the newest source into the next patch version. To start a
version before editing:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/new-version.ps1
# Edit the new numbered source, then:
.\build.bat -SourceFile 0.9.197.cpp
```

The filename above is an example; use the version the starter actually creates.
The release command embeds root README.md in the working source, runs repository
checks, links the real Windhawk host DLL, and runs the full standalone and
DLL-unload suites. Only after success does it move root numbered
sources (and legacy mod.cpp, if present) into previous-versions and copy the
tested release to latest.cpp. It then keeps only the 15 newest source versions
in previous-versions, including the published version, ordered by numeric version.
The legacy mod.cpp baseline counts toward this limit; unrelated files and
subdirectories are left alone. The published release's archive and latest copy
are byte-identical.
The build also generates `gpu-accelerated-explorer-view.minified.wh.cpp` for
test-device installs. It removes ordinary C++ comments and collapses whitespace
and code lines, retaining literal contents, token boundaries and preprocessor
directives. Windhawk metadata and settings remain intact; the embedded README
becomes a short generated-file notice. This export is marked read-only and is
never used as an upstream source. Edit the numbered working source and rebuild;
downstream edits are discarded. Both the regular and minified sources must first
compile and link for ARM64, then for x64, against the matching installed Windhawk
host libraries before publication. A failed ARM64 gate stops before the x64
compilation/runtime suites; missing ARM64 host libraries also fail the build.
ARM64 binaries are compile-checked, not executed on the x64 test host. Compiler
fixtures also verify minification of macros, comments and string literals.
Conflicting archives and downgrades fail without overwriting history. A failed
run retains the working source and temporary binaries, and leaves latest.cpp
unchanged, without pruning archives. Update CHANGELOG.md with the results after
testing.

## Hook check (advisory)

Every run that builds the pipeline also starts `hook-symbol-check.ps1` beside
the tests and prints its report (`HOOK CHECK:` lines) after them; it never
changes a result. It reads from the mod source every Windhawk symbol hook, every
hooked export and every function looked up by name, then checks each one in the
first and latest build of every Windows 11 version and Windows 10 22H2
(Winbindex index, Microsoft symbol server; `hook-symbol-reader.cpp` reads PDBs
with Windows' dbghelp). Downloads are cached under
`%LOCALAPPDATA%\gpu-overlay\symbol-cache`; an unreachable server is retried for
two minutes, then the check reports itself skipped. Hotpatch images (partial
binaries) are skipped for the previous full build. Insider and ARM64 builds are
not indexed and not checked.

## Parallel execution

Double-click root `test-mod.bat` and enter or drag in a numbered working
`.cpp` path. Press Enter to use the same source selection as `build.bat`.
Both commands run the same release checks. Test-mod collects ordinary
failures while later tests continue, then offers to publish if every check
passes. Answer Y or press Enter to publish the tested build without rebuilding,
or N to keep the working source. Build stops on the first test failure and
publishes automatically after success.

Both commands respect Parallel and Serial scheduling and the same fixed
120-second limit. Injection or unsafe process cleanup stops either run.
Test-mod retains binaries, failure logs, and reports in the results directory.
For a focused diagnosis without publication, use
`scripts/test-mod.ps1 -SourceFile <source> -Tests name1,name2`.

Every regression is one entry in `tests/regression-manifest.h` and runs in its
own process, with its own mod globals, COM apartments, window classes, workers
and private fixture directory. No test can depend on another test's state.
The runner starts all Parallel entries first (up to `-Jobs` processes; default
derived per machine: physical cores less four, at least two, at most 32), then
each Serial entry alone. By default the gate stops at the first failure,
cancels running tests and leaves unstarted tests pending.
It names crash codes (access violation, fail-fast,
stack overflow...), prints the crashing test with its option/view context, and
fails a test that exceeds `-TestTimeoutSeconds` (default 120) instead of
blocking the gate. Up to two compiler processes run concurrently.

```powershell
tests/run-regressions.ps1 -SourceFile 0.9.341.cpp                     # release gate, machine default
tests/run-regressions.ps1 -SourceFile 0.9.341.cpp -Jobs 2             # explicit override
tests/run-regressions.ps1 -SourceFile 0.9.341.cpp -Tests option-effects-list,touch-input
background-regression.exe --list-tests                                # name, concurrency, gate, resources
background-regression.exe --test option-live-sweep-details            # one test, this process
```

`-Jobs 1` runs everything sequentially. Historical focused flags (`--touch`,
`--options`, ...) still select the matching manifest entries. Failure
preserves binaries, per-test stdout/stderr logs, timing CSVs and any pixel
evidence (`*.bmp`) in the printed artifact directory; `-KeepArtifacts`
retains binaries after success too. Assertions stay unchanged. Each test runs
once: a failure is a failure and is never retried. Compiler errors stop at
their compile gate.

Before compiling, a short probe process checks whether Windhawk (or another
mod engine) injects into new processes; if it does, the run stops at once as
pending. During the run, observed injected Windhawk modules, blocked process launches, and incomplete
process/output cleanup make checks **pending**, rather than proving a test bug.
Module observation is best effort: the runner cannot identify every injector or
infer interference from an unexplained failure. It does not change Windhawk
settings. Pending checks block publication with a nonzero exit, even if other
checks pass. A process that cannot be reaped stops the run;
uncompleted checks remain pending. Process termination and output draining have
bounded cleanup waits instead of waiting forever.

The printed result directory retains `build-report.json` (release command),
`test-run-report.json`, `regression-report.json`, `regression-summary.csv` and
`regression-attempts.csv`, with one result per test.
Clean runs retain logs/reports and remove binaries unless
`-KeepArtifacts` or `-Coverage` is used. `-OutputDirectory` selects an artifact
directory (repository-relative or absolute); it must be empty so earlier results
cannot be overwritten.

There is no repository build sandbox. A restricted Windows execution token
(including an AppContainer) is reported as pending before creating a release or
starting compilers. Launch `build.bat` in an ordinary terminal, or have the
execution host approve an unrestricted rerun. A child process inherits its
parent's restrictions; the build cannot restart itself outside an externally
imposed sandbox. Administrator elevation is not normally required.

Native popup coverage runs filesystem, archive and delegated providers in
separate processes/private desktops. Each keeps its own failure deadline and
checks the same Details/List/grid menus and selection states.
Rename painting uses the same process-owned private desktop, with in-bounds
windows so USER delivers actual client paints. Child exit releases native
worker desktop attachments before the parent checks desktop cleanup.

## Code coverage

`build.bat -Coverage` runs the full gate with compiler-measured line,
function, region and branch coverage. Focused runs also support `-Coverage`:

```powershell
tests/run-regressions.ps1 -SourceFile latest.cpp -Tests drag-preview -Coverage
```

Install `llvm-cov` and `llvm-profdata` matching Windhawk Clang's major version.
Discovery checks Windhawk, `LLVM_HOME`, PATH and the standard LLVM installation;
`-LlvmToolsDirectory` selects another directory. No additional tools are needed
for ordinary builds. The coverage selftest verifies parallel profiles, branch
outcomes, uncovered lines/functions and profile writing on actual DLL unload.

The printed `coverage/html/index.html` highlights executed and missed code.
`summary.txt`, `coverage.json`, `coverage.lcov`, `uncovered-functions.json` and
`uncovered-lines.json` support review and automation. `run.json` records the
source hash, binaries, test outcomes and whether the run passed. Reports and
instrumented test binaries are retained even after failure. Profiles are unique
per process and binary; shared worker counters use atomic updates.
`source.cpp` preserves the measured source after publication archives it.
HTML generation uses that verified snapshot. The gate checks actual index
totals against LLVM's measurements and follows the annotated source link;
empty reports and missing source pages fail even if LLVM exits successfully.
Uncovered functions combine all binary/template variants of each source
definition; an unused variant cannot mark an executed definition uncovered.
The line list identifies physical source lines with zero LCOV execution counts.

Only the selected mod source is instrumented, in the standalone suite and
unload DLL. Release DLLs stay uninstrumented. Results describe the compiled
test configurations, not live Explorer, hardware input, excluded preprocessor
branches, or displayed frames. Executing a line does not prove its behavior was
asserted; crashed or terminated processes may leave no profile. A partial run
is not a full-suite coverage baseline. The implementation uses LLVM's
[source-based coverage](https://clang.llvm.org/docs/SourceBasedCodeCoverage.html).

## Writing a regression

1. Write `static void TestSomething(const std::wstring& fixture)` in a
   `tests/*-smoke.h` header included by `background-regression.cpp`.
2. Add one line to `tests/regression-manifest.h`:
   `REGRESSION("something", PARALLEL, TestSomething(fixture)),`
   `tests/repository-regression.ps1` fails if a `Test*` function is not
   reachable from the manifest.
3. Run it alone (`--test something`) and beside the full suite at the
   machine's default parallelism; both must pass.

**Every test finishes within 120 seconds. This is a fixed ceiling, not a
default.** Tests are deterministic; there is nothing a test needs a large
buffer for. There are no per-test timeouts, and `-TestTimeoutSeconds` can only
lower the limit (for diagnosis), never raise it. A test that comes near the
limit is split into smaller manifest entries along its natural dimensions, as
`rename-appearance-{user32,comctl32}-{96,144,192}` is. Each test runs once,
and the default gate stops at the first failure.

**Parallel is the expected declaration.** Isolation comes with the process:
- Create files only under `fixture`; never use user folders or fixed paths.
- Use the existing substitutes: `FocusFixture` (focus/foreground/visibility),
  `ClipboardFixture`, `PointerFixture`/`ModifierFixture` (cursor/keys),
  `StyleFixture` (DPI, theme, Shell settings), `UiLocaleFixture` (UI
  language), `AnimationClockFixture` (time), `RepaintFixture` (the mod's own
  repaint requests; the desktop can invalidate any top-level window, so never
  assert an empty update region).
- Assert "still animating" only at a held `AnimationClockFixture` instant, or
  with a time-independent witness (for example, that a motion started): a busy
  or in-use PC can deschedule the test for longer than any UI transition.
- Observe only this process: `Regression::Activation::Capture()` instead of
  comparing the desktop's foreground window, private desktops for real
  popups, `SHCNF_FLUSH`/explicit Shell refresh rather than assuming the
  machine-wide Shell notification broker delivered an event.
- Wait for completion signals (receipts, accepted sequences, pending flags)
  with `Eventually`; deadlines are failure bounds, not sleeps.
- **Judge an outcome once its work has completed; never poll for the
  outcome itself.** `Eventually(outcome, 30000)` turns every wrong outcome
  into a 30-second stall (and a Shell failure often dings meanwhile). Instead:
  - Synchronous calls (`SetNameOf`, `IFileOperation::PerformOperations`, a
    Shell verb invoked with `CMIC_MASK_FLAG_NO_UI`, Copy/Cut) have finished
    when they return: check the disk or clipboard right after them.
  - Deliver the Shell's report yourself with `SHChangeNotify(...,
    SHCNF_FLUSH)` (it returns once delivered), then wait only for the mod's
    own completion state (no queued jobs, no pending flags: `Live::Settled`
    in `inline-dirs-live-smoke.h`) and check the outcome once.
  - A wait whose completion state is reached without the expected result
    returns at once and fails (see `Present` in
    `inline-dirs-live-parity-smoke.h`); the deadline then only catches a
    hung worker.
  - A known instant (a double-click time, an animation end) is emulated by
    setting the due time or using `AnimationClockFixture`, not waited out.
- Assertions never depend on elapsed time; print timings as `PROFILE`.

**Serial is only for machine-wide state no process can isolate**, declared as
`SERIAL(Regression::Resource)`: `InputDesktop` (real foreground, SendInput,
cursor), `Clipboard` (real clipboard), `SystemSettings` (SPI_SET*, broadcasts,
HKCU writes), `QuietCpu` (benchmarks whose output is an uncontended timing),
`RecycleBin` (the Shell's delete verb recycles whatever `CMIC_MASK_SHIFT_DOWN`
says, so a test that deletes through it, and any probe that enumerates the
bin, shares it; a recycling test removes exactly its own items afterwards).
This is enforced, not advisory. In test code these APIs claim their resource
(`tests/regression-guards.h`); fixtures call `Regression::Claim`. A Parallel
test that claims fails with `CONCURRENCY: ... is not declared Serial(...)`,
and a Serial test that never claims its declared resource fails with
`CONCURRENCY: declared Serial(...) but never used it`. If a test fails only
in parallel, find the shared state and isolate it; do not declare Serial.

Add `Regression::Scope scope("view=List dpi=144")` around loops: the text is
attached to assertion failures and printed with crashes.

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

## User option tests

Option coverage is complete by construction:
- `OptionCatalog` (`tests/options-smoke.h`) lists every option with its
  default (and integer limits). `user-options` checks exact schema, defaults,
  limits, choices and bindings.
- `OptionEffects::kCoverage` (`tests/option-effects-smoke.h`) names, for each
  option, the release test that asserts its visible effect.
  `option-coverage` fails when an option lacks either.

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

To cover a new option: add it to `OptionCatalog`, assert its result in an
option-effects test (compare against an independent expectation, not the mod's
helpers) and name that test in `kCoverage`.

Prerequisites fail explicitly: touch probes require a discoverable private
digitizer with nonempty Windows calibration (API/error/count diagnostics are
printed on failure), graphics probes require usable D3D/D2D/DComp targets, and
native rename color checks require a live visible editor, a nonempty client
update region and actual Windows paint delivery through `UpdateWindow`.
Native-key deferral uses scoped private modifiers/focus
instead of retrying against the user's input state or skipping rejection.

## Toolchain discovery

Use `-WindhawkDirectory "path\to\Windhawk"` for either script, or set
`WINDHAWK_HOME` to the installation root (the directory containing Compiler
and Engine). Otherwise discovery checks registered installations, windhawk.exe
on PATH, and Windows' Program Files locations. Invalid explicit configuration
fails instead of silently falling back to another installation. Paths may
contain spaces or Unicode. Relative source paths are rooted at the repository.

## Focused or historical tests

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

`native-tab-command-trace.wh.cpp` is a temporary Windhawk diagnostic, not a
regression test. Enable its debug logging, use the native **Open in new tab**
menu item once and middle-click a folder once, then save the `[TabTrace]` lines
and disable it. It records command initialization/execution, browser flags,
tab creation and module-offset stacks while passing native arguments and return
values through unchanged. It does not log folder names or PIDL contents.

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

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tests/run-regressions.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File tests/run-regressions.ps1 -SourceFile previous-versions/0.9.195.cpp -TestArguments --selection
powershell -NoProfile -ExecutionPolicy Bypass -File tests/repository-regression.ps1
```

The default source is latest.cpp. `--icon-alpha` compares real Shell icon decoding
with independent native bitmap bytes and transparent PNG references, plus GPU edge pixels
on dark/light backgrounds, RTL/LTR, Cut opacity and 24..256px sizes. Set
`GPU_OVERLAY_ICON_ALPHA_PREVIEW` to a PNG output path for a comparison image.
See the [alpha investigation](../docs/icon-alpha-0.9.240.md).
`--icon-sizing` exercises a private native ICO through the actual image-list
worker while its image factory supplies a framed fallback. It checks list zoom
cache reuse, presentation handoff, GPU target recreation and offscreen grid/list
fitting. Manual read-only `icon-source-probe.cpp` and `icon-pipeline-probe.cpp`
accept an explicit source item and private output location; normal tests never
read user folders. See the [sizing investigation](../docs/icon-sizing-0.9.257.md).
`--shell-provider` compares a private folder shortcut's items with its Shell
provider, including native identities, metadata, selection, hidden and empty
targets, sorting, and target change watching. It also runs under `--filesystem`.
`--provider-navigation` exercises real private provider hierarchies, including
nested archives, deep and empty folders, Unicode, return navigation, native/GPU
toggles, refresh, column catalogs, PIDL watches, and stale selection cancellation.
Default menus are native; command invocation is captured. Deeper archive roots
use private materialized copies so no associated application is launched.

`--paste-focus` routes archive Copy and frame/GPU Paste through a private
clipboard stand-in backed by a real virtual Shell data object and stream.
It asserts one command for a queued key across repeated accelerator tables,
dispatch, WndProc and reentrant menu resolution/invocation. Release/repress in
one tick, dispatch-only input, pending command deduplication, independent tabs,
empty/loading destinations, selected folders and editor/modal/stale-view guards
are covered without changing the user's clipboard or focus. Native command
invocations are intercepted. The corrected 0.9.250 test fails on 0.9.249;
the old test incorrectly expected duplicate invocations for the same message.

`--profile-identity-probe` is an explicit read-only OS integration probe of an
already-open Explorer profile view, discovered through Windows APIs. It checks
the actual names worker against the native provider and performs no selection,
navigation, focus changes or commands in that view. It is excluded from the
default private-fixture suite. See the [binding investigation](../docs/profile-provider-0.9.271.md).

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
[native menu investigation](../docs/context-menus-0.9.287.md).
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
See the [grouping animation investigation](../docs/grouping-animation-0.9.302.md).
These
checks exercise real DefView command dispatch; they do not emulate mouse input
in the modern presenter. The unload suite verifies that the native command
subclass is removed before DLL retirement. See the
[command-routing investigation](../docs/context-menu-commands-0.9.301.md).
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
[selection feedback](../docs/context-menu-feedback-0.9.289.md) and the
[asynchronous replacement handoff](../docs/context-menu-feedback-0.9.290.md).
`--selection`
also checks mixed path/opaque provider keys and alternate canonical PIDLs.
`--drive-bars` checks remaining-space inline tracks, wide/narrow resizing,
intrinsic label/font updates, fitting at standard/custom DPI, canonical
source versus live column bounds, moved Name columns, LTR/RTL, reversal and the
settled handoff, plus offscreen GPU source pixels. See the
[storage-bar investigation](../docs/drive-bars-0.9.243.md) and
[remaining-space refinement](../docs/drive-bars-0.9.244.md).
`--smart-refresh` checks retained metadata with blocked providers, unchanged
results without repaint, changed and empty values, stale-result cancellation,
and independent This PC capacity updates. These are private component tests;
they do not operate a live Explorer context menu.
`--large-tiles` checks drawing backpressure at
one large icon per row, GPU sampling times and LTR/RTL Cut pixels; see the
[large tile report](../docs/large-tile-rendering-0.9.239.md). These are private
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
middle trimming, opacity and RTL. See the
[165 Hz investigation](../docs/dense-grid-0.9.260.md).
`--animation-continuity` runs the grid-zoom and view-mode retarget checks; their
instantaneous geometry comparisons use a scoped test clock without changing
production animation timing.
`--options` checks all exposed settings,
clipping measurements and real asynchronous resize fitting; see the
[coverage notes](../docs/options-regression-0.9.218.md). Supported focused suites are --selection,
--graphics, --scrollbar-input, --navigation, --rtl-windows, --native-viewport, --live-sort and
--unload. Focused runs never publish or archive. The runner builds from a
selected-source header rather than shell-escaped macro strings, so source
selection works in Windows PowerShell 5.1 and PowerShell 7.

`--styles` checks native foreground precedence when theme/app backgrounds
disagree, repeated maintenance/settings refreshes, transient/invalid lookups,
high contrast, independent tab caches, malformed fonts, invalid sizes/DPI and
real offscreen text/chrome pixels. `--options` also checks failed accent and
wheel lookups. See the [foreground correction](../docs/style-fallbacks-0.9.252.md)
and [original style audit](../docs/style-fallbacks-0.9.251.md).

It also counts color-provider calls during six real private directory jobs and
48 maintenance passes, checks coalesced system/theme/accent/dark-mode and mod
settings events, and verifies tabs update with the toggle button disabled.
See [event-driven style resolution](../docs/style-events-0.9.253.md).

It also asserts no periodic Shell visibility queries, coalesced sent settings
broadcasts, deferred inactive/animating tab updates and This PC visibility
reconciliation. A due production capacity timer uses a blocked synthetic volume
to check that capacity work stays off the UI and does not request device
identities on subscribed views; drive events and missing-subscription recovery
still request them. Rename focus-restoration checks use substituted state and
do not depend on the desktop foreground window staying unchanged. See the
[polling and retry audit](../docs/polling-audit-0.9.254.md) for remaining findings.

`--column-bridge` checks cold/delayed native column acquisition, per-directory
content acknowledgements, unchanged scan publication and native frame/host
resizing through actual attachment. Published-model checks reject provisional
horizontal overflow while native column discovery/fitting settles; the vertical
geometry remains available. See the
[bridge investigation](../docs/column-readiness-0.9.219.md). The separate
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
See the [UI Shell call refinement](../docs/selection-ui-0.9.255.md).

Tests do not install the mod or inject into Explorer. They create private
temporary fixtures and offscreen windows, substitute clipboard/focus APIs, and
never implicitly inspect a local D: drive or user folder. OS icon/SysWOW64 and
Recycle Bin integration probes discover their real locations and are read-only.
Graphics availability can affect those checks; CPU submission timings are not
measurements of frames displayed by the monitor. Binaries are removed on success
and retained at the printed temporary path on failure.

The optional `inspect-crash-dump.py <dump> [matching-DLL-directory]` helper uses
Python 3's standard library. Python is not needed for the build or tests.
[Pipeline tracing](PIPELINE-TRACING.md), [UI diagnostics](UI-TRANSITION-DIAGNOSTICS.md)
and [release history](../CHANGELOG.md) contain investigation details.

## Coverage

### Sorting and preprocessing references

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
still pass correctness checks. See [the original baseline](../docs/preprocessing-0.9.303.md)
and [the sorting optimization reference](../docs/preprocessing-0.9.304.md).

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

Each version remains one installable Windhawk source file. Each overlay owns lazily started enumeration, layout, native names, selection identities, column catalogs, association icons, watch setup and cache-reclamation lanes. Three private Windows thread pools independently allow up to four per-file icon, property and capacity callbacks each. Pools have their own callback environments, work objects and queues; they never use the default process pool or another tab's capacity. Existing workers accept jobs without taking the global lifetime lock. Pool initialization starts OS threads under only the owning tab's gate. The shared regulator only retains, stops, joins and reclaims worker groups; it never schedules directory or provider work between tabs. A closed tab can remain retained while an uninterruptible Shell provider is inside its call. No thread is forcibly terminated, and DLL unload joins those calls before code is unloaded.

The 64-item threshold limits direct UI-thread parsing, not selection size. Larger groups resolve relative PIDLs on their overlay's selection lane, then use the same native commit and verifier as small selections. Old identities retire off the UI thread. Preparation is cancelled by a newer selection or navigation. Native selection is cleared during preparation so commands cannot act on the preceding group; pending Delete/Cut/Copy shortcuts and context menus resume after commit while their tab remains active. Commands use native canonical verbs with captured modifier flags; deferred menus retain the selected identities even if the viewport moved. Selected-PIDL enumeration uses bounded reads and a hash index, without walking unrelated native rows. [SHGetDataFromIDList](https://learn.microsoft.com/en-us/windows/win32/api/shlobj_core/nf-shlobj_core-shgetdatafromidlistw) reads cached PIDL information; [canonical CompareIDs](https://learn.microsoft.com/en-us/windows/win32/api/shobjidl_core/nf-shobjidl_core-ishellfolder-compareids) distinguishes identity from stale size/time data. Capture and autoscroll end before native COM calls. Owned selection echoes preserve the viewport; an intentional scroll clears that ownership so external reveals can work again.

Cold loads publish names at the first available entry and grow the provisional prefix to the captured viewport (up to 256 rows). Native column-provider queries wait for the first content submission. Sorting and grouping can replace provisional order later. Folder navigation can use a confirmed prefix; native selection and file mutations require a complete snapshot. Cached returns move vectors and use the existing path index for ancestor selection. Failed navigation rolls back through one reset path; a slow request is not rolled back merely because two seconds elapsed.

New-tab startup has an explicit first-content boundary shared by filesystem and native-backed views. Lifecycle hooks and native suppression are prerequisites; they are installed before optional setup and remain available for an initial native-only view mode. Names use viewport bounds until native columns become available. The first-content marker requires drawable content, rather than counting an invisible name snapshot. Visible icons can start with names. Clipboard, drag/drop, provider/event subscriptions, touchpad setup and drive-capacity probes follow in separately posted stages. Transient view-mode, geometry, suppression or item-readiness failures retry through composition pacing without changing the user's GPU preference. Graphics initialization rejects nested paint/resize transactions. Native host visibility is held independently of rendering. ShowWindow and ShowWindowAsync calls are constrained; direct and deferred positioning force HIDEWINDOW before USER applies them. A host subclass rejects WS_VISIBLE changes before layout. Region resets cannot expose the host. Overlay geometry follows the dedicated content host rather than requiring its hidden child list to finish layout. Unload removes host subclasses and drains active window callbacks before releasing DLL code. Newest-first Shell discovery has no 64-tab limit; discovery messages coalesce and a frame guard prevents duplicate overlays during nested Shell message loops.

This PC is enumerated through [IShellFolder::EnumObjects](https://learn.microsoft.com/en-us/windows/win32/api/shobjidl_core/nf-shobjidl_core-ishellfolder-enumobjects) on its own worker. There is no ItemCount/Item/view-cache readiness fence. Fast filesystem rows are published from their PIDL paths before virtual-name resolution; volume labels and capacity are background metadata. Rows retain both absolute and relative PIDLs, and selection/caret/menu/drop paths share one child-identity conversion. Opening a known drive does not require native row numbers. No logical-drive shortcut or cross-tab snapshot cache is introduced.

The supplied 0.9.113 log showed graphics ready in 16–31 ms, with first content at 125, 250 and 391 ms after attachment. The new `[GPU names] ENUM` and `RECEIVE` logs distinguish namespace execution, queue/delivery delay and first presentation. These stages support live diagnosis; standalone checks do not establish an Explorer latency improvement.

The harness verifies behavior and isolation, not Explorer's end-to-end latency or freedom from every visual artifact. Validate the mod in Explorer with repeated Ctrl+T into This PC, rapid Back/Forward, slow network/provider paths, multiple tabs, view toggles, and unload. Logs under `[GPU startup]` report `CORE_READY` (including GPU setup time), `FIRST_CONTENT` (attach-to-submit), and each deferred `FEATURE_STEP`; existing first-populated-paint logs track navigation separately. Use ETW/WPA for actual presentation and Shell timings. Nonblocking submission follows the [DXGI presentation contract](https://learn.microsoft.com/en-us/windows/win32/direct3ddxgi/dxgi-present); driver work and filesystem/provider latency still require measurement.

The rebuilt 0.9.118 starts from 0.9.117; the previously rejected versions were discarded. It reuses per-tab DirectWrite layouts, starts structural transitions at first successful submission, and rebases overlapping directory snapshots onto submitted row geometry. Ghosts remain until the final layout submits successfully. Idle Shell probes and column fitting wait for structural movement to finish.

