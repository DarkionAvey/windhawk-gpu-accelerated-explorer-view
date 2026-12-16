# Repository instructions

## General approach 
- Do not hardcode solutions just to satisfy the user requests. You should 
  investigate the issue in the broader sense and not just to say I fixed the
  exact behavior that the user talked about. You should also assess other similar
  situations where related bugs could arise. Do not implement weak and nonsenesical 
  approaches like timers with emperical intervals or assumed ui sizes; these should
  be wired to known broadcast events and dynamic retreval.
- If you do not have enough evidence of the cause of the issue, do not guess 
  and simply indicate to the user that you need further details or log dumps.
- When implementing new feature, assess what other aspects could be implemented
  along with it, to either improve stability or the usability to the user.
- Be conservative and smart with implementing code. Not every little request 
  needs a 100-line code change.
- Reuse existing methods and shared logic before writing new methods. Check
  existing callers before adapting shared code so their behavior is preserved.
- Call out behavior changes that conflict with existing behavior, defaults, or
  user expectations in the draft review summary. Explain what changes, when it
  changes, and why.
- Assess entangled messages and queues. Do not assume your regression tests cover
  real life usage scenarios.
- Do not create manufactured messages for regression tests. Use Windows’ default 
  handler and existing APIs to emulate IO. The unit tests often create artificial 
  settings that are not capturing the true behavior of the system.
- Implement best code practices. Do not wait for the user to spell it out for you.
- Prioritize immediate names/layout and responsive input. Resolve optional
  metadata/icons on existing tab-owned lanes. Keep cold provider calls, waiting,
  cache cleanup and unbounded work off the UI thread.
- Tabs own their state, queues, caches and workers independently. Shared
  lifetime regulation manages teardown; it does not serialize tabs' work.
- Preserve native-host suppression before layout and restore native visibility
  on fallback/unload. Never expose both native and GPU lists.
- Adapt shared geometry, input, animation and enrichment paths before adding
  parallel implementations. Preserve continuous input and concurrent scrolling.
- For theming, short-circuit the affected drawing operation when the resolved
  value disables it. Skip the border for `border-width="0px"` or a fully
  transparent border, and skip the shadow for zero opacity. A zero corner
  radius skips rounding and still draws the artwork.
- Respect owner STA/COM boundaries, cancellation generations and callback
  draining before DLL unload. Do not forcibly terminate provider threads.
- Never show hardcoded English (or any fixed-language) text to the user:
  message boxes, tooltips, captions, labels, notices. Load the text from
  Windows' own localized resources (LoadStringW on the owning system module,
  FormatMessageW for error text, property-system display names) and keep the
  resource identifier beside a comment naming its owner. When no localized
  resource exists, log the condition (behind the logging option) instead of
  inventing a fallback string. Log lines themselves stay English.
- Preserve RTL/LTR, DPI, focus, clipboard, selection and cached-data behavior.
  Tests use private temporary fixtures and substituted clipboard/focus APIs;
  they must not depend on user folders or change the user's clipboard/focus.
- Only intentional read-only OS/Shell integration probes may use real system
  resources; discover those locations through Windows APIs. Synthetic drive
  strings used as identities must not become filesystem assumptions.
- When implementing a new feature, think of how existing mod features could
  or should play with the new feature, like for example if the user asks for 
  copy/cut icon animations, think should the animation be played when renaming
  a file, ctrl+wheel zooming, change of dir contents, etc. So it is not just 
  implementing the feature, but actually fitting it in the grand design of the mod.

## Windhawk submission rules

The Windhawk mod checker rejects or flags these; keep the source clear of them.
- One statement per line where a line would be long: never pack three or more
  statements into one line of more than 150 characters (`tests/submission-lint.ps1` checks these rules before every regression run). Split them.
- Do not use `WH_EDITING`, do not `#undef`/redefine Windhawk symbols
  (`Wh_Log`, `Wh_GetIntSetting`, ...) and do not call `InternalWh_*` APIs.
  Gate or wrap Windhawk calls with the mod's own names instead (logging goes
  through `ModLog`, which checks the "Log verbosity" option and calls `Wh_Log`).
- Never refer to files of this repository (`docs/`, `tests/`, `tools/`, probe or
  test file names) in the mod source. The Windhawk repository does not have them.
  Write the facts the code relies on in the comment itself, briefly.
  Links in the README and setting descriptions are allowed.

## Regression tests

- When starting a new mod draft, wait for the user to review and explicitly
  confirm the draft before writing or editing tests or running any regressions.
- Read `tests/README.md` "Writing a regression" before adding a test. Every
  test is one line in `tests/regression-manifest.h` and runs in its own
  process; tests never rely on another test's state or order.
- Declare `PARALLEL`. `SERIAL(Regression::...)` is only for machine-wide state
  (input desktop, real clipboard, system settings, uncontended benchmarks)
  and is verified at run time: an unclaimed or undeclared resource fails the
  test. If a test fails only in parallel, find and isolate the shared state
  (private fixture, substituted API, per-process observation); never declare
  Serial to hide it, and never relax or retry an assertion.
- To check the whole suite, run `test-mod.bat` (it keeps going after ordinary
  failures and lists them all in one run). Do not run the full gate, fix the
  first failure and rerun everything again one failure at a time. Use
  focused `-Tests` runs only for the tests being changed.
- After draft confirmation and before reporting a release, run the new test
  alone (`--test name`) and with the full suite at the default parallelism.
  The scripts derive it per machine
  (physical cores less four, at least two); do not hardcode a job count.
- **Every test must finish within the fixed 120-second limit. There are no
  per-test timeouts and the limit is never raised, "just to be safe" or
  otherwise.** If a test approaches the limit, split it into smaller manifest
  entries along its natural dimensions (DPI, control set, view mode), as the
  `rename-appearance-*` entries are. A test that needs longer is a test to
  restructure, not an exception to grant. The runner rejects higher limits.
- A failure is final: tests run once, are never retried, and the first
  failure stops the whole run. Do not add retries or tolerance to hide flaky
  timing; find and fix the cause.
- Never poll for an outcome with a long deadline (`Eventually(outcome,
  30000)`): a wrong outcome then stalls the run for the whole deadline.
  Complete the work deterministically (synchronous calls, `SHCNF_FLUSH`
  deliveries), wait only for the mod's own completion state, and judge the
  outcome once, failing at once. See tests/README.md "Writing a regression".
- A new or changed user option needs an `OptionCatalog` entry, an effect
  assertion against an independent expectation (pixels, DPI arithmetic,
  DirectWrite measurement; not the mod's own helpers) and a
  `OptionEffects::kCoverage` entry. The live sweep derives its values from the
  schema automatically.
- Do not write documents or thoughts or discoveries to 'tests/'. This dir is 
  strictly for tests. Move your thoughts to 'docs'.

## Source and release workflow

- `latest.cpp` is the current published Windhawk source. Read its `@version`
  header to determine the current release. `mod.cpp`, if present in the archive,
  is the preserved 0.9.112 baseline, never the development target.
- Historical sources live in `previous-versions/`. Never edit or overwrite them.
  After successful publication, the build deletes all but the 15 newest source
  versions, including the published version. Preserve the retained files' bytes.
- Before editing the mod, run
  `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/new-version.ps1`.
  This copies the newest source to the next numbered filename in the root and
  changes its version header. `-Version 0.9.N` selects an explicit newer version.
  Continue an existing unfinished working version instead of creating duplicates.
- Edit the numbered working copy only. Do not edit `latest.cpp` directly.
- After the user confirms the draft, run
  `build.bat -SourceFile <working-version>.cpp` before reporting a release.
  This syncs README, links the Windhawk DLL, runs repository regressions and the
  full C++/DLL-unload suites, then moves all root version sources to
  `previous-versions/` and publishes an identical `latest.cpp`.
  Without `-SourceFile`, the command chooses the newest root working source or
  creates the next version if none exists.
- Failed tests leave the working source and diagnostic binaries available;
  they must not publish `latest.cpp`. Fix and rerun. Do not bypass this gate,
  overwrite an archive conflict, or report a release finalized after failure.
- Focused tests use `tests/run-regressions.ps1 -SourceFile <source>` and do not
  publish or archive. Always select the version being developed. Paths passed
  to scripts are repository-relative or absolute, independent of shell cwd.
- Toolchain discovery uses `-WindhawkDirectory`, `WINDHAWK_HOME`, Windows
  installed-app registration, PATH and Program Files locations. Add no local
  username, fixed drive, Codex runtime or private directory dependency.

## Documentation

- `README.md` is public user documentation and the source of the embedded
  Windhawk README. Keep it clean, minimal and focused on use and installation.
  **Do not turn README.md into a changelog, audit dump or test report.**
- Add user-readable changes to `CHANGELOG.md`. Keep technical
  investigations in `docs/`. Do not make it verbose.
  Do not write documents or thoughts or discoveries to 'tests/'. This dir is 
  strictly for tests.
 - For `CHANGELOG.md`, add change code for each changelog item, like ADDED/FIXED/IMPROVED/REMOVED.
  Group these with others, so that all ADDED items are together, then line break, 
  then IMPROVED items together, then line break, then FIXED items together, then line
  break, then REMOVED items together. This makes it easier for the user to read.
  The changelog should be natural common simple language.
- Do not hand-edit the embedded Windhawk README; the build replaces it from
  root `README.md`. Avoid C++ comment terminators in README content.
- Distinguish offscreen component tests and CPU submission measurements from
  live Explorer behavior and actual displayed frame rates.
- For `docs/`, follow `docs/README.md`: name documents by their content, not
  the mod version. Measured findings go in `docs/probes/`, open work in
  `docs/todo/TODO.md` (remove items when done), designs in `docs/design/`,
  test documentation in `docs/testing/`.
