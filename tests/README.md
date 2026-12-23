# Building and testing

Requires Windows 11 x64 and a Windhawk installation with its bundled Compiler
and matching x64/ARM64 Engine import libraries. No Python, fixed drive letter or
user-specific folder is needed.

- [Test catalog](../docs/testing/test-catalog.md): what each test and focused suite checks.
- [Flaky tests](../docs/testing/flaky-tests.md): known machine-state failures and the restart check.

## Release

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/new-version.ps1
# Edit the numbered source it creates, then:
.\build.bat -SourceFile <version>.cpp
```

`build.bat` (from any working directory) embeds root README.md, runs the
repository checks, compiles and links for ARM64 then x64 against the installed
Windhawk host libraries, and runs the full standalone and DLL-unload suites.
ARM64 is compile-checked only. Only after every check passes does it archive the
root sources to `previous-versions/`, publish an identical `latest.cpp` and
Windhawk export, and keep the 15 newest versions. A failure, conflicting archive
or downgrade publishes nothing and keeps the working source and binaries.

If a build fails only on [known-flaky tests](../docs/testing/flaky-tests.md), it
reruns them on the published version and prints `RESTART NEEDED` or
`DRAFT REGRESSION`.

`test-mod.bat` runs the same checks but keeps going after ordinary failures and
asks before publishing. A hook check (`HOOK CHECK:` lines) runs beside every
pipeline build; it is advisory and never changes a result.

## Running tests

```powershell
tests/run-regressions.ps1 -SourceFile <version>.cpp                   # full gate
tests/run-regressions.ps1 -SourceFile <version>.cpp -Tests name1,name2
background-regression.exe --list-tests
background-regression.exe --test <name>
```

- Every manifest entry runs in its own process. Parallel entries run first, up
  to the machine default (physical cores less four, at least two), then each
  Serial entry alone. Don't hardcode `-Jobs`.
- Each test runs once. The first failure stops the run; failures are never
  retried.
- Injected modules, blocked launches or incomplete cleanup make a run
  **pending**, not failed. Pending also blocks publication. A restricted token
  (sandbox, AppContainer) is pending too: run from an ordinary terminal.
- Results (`build-report.json`, `regression-report.json`, per-test logs, timing
  CSVs, pixel `*.bmp`) stay in the printed directory. Binaries are kept on
  failure, or with `-KeepArtifacts`.
- Focused runs never publish. Relative paths resolve from the repository root.

**Coverage:** `build.bat -Coverage`, or `-Coverage` on a focused run. It needs
`llvm-cov`/`llvm-profdata` matching Windhawk Clang (or `-LlvmToolsDirectory`)
and writes `coverage/html/index.html` plus JSON/LCOV. Executed code is not the
same as asserted behavior.

**Toolchain:** `-WindhawkDirectory`, then `WINDHAWK_HOME`, the registered
installation, PATH and Program Files. An invalid explicit path fails instead of
falling back to another installation.

## Writing a regression

1. Write `static void TestSomething(const std::wstring& fixture)` in a
   `tests/*-smoke.h` header included by `background-regression.cpp`.
2. Add one line to `tests/regression-manifest.h`:
   `REGRESSION("something", PARALLEL, TestSomething(fixture)),`
   (the repository check fails on unreachable `Test*` functions).
3. Run it alone, then with the full suite at the default parallelism.
4. Describe it in the [test catalog](../docs/testing/test-catalog.md).

**120 seconds is a fixed ceiling.** It is never raised and there are no
per-test timeouts. A test near the limit is split along its natural dimensions
(DPI, control set, view mode), as the `rename-appearance-*` entries are.

**Declare Parallel.** Isolation comes with the process:
- Files only under `fixture`, never user folders or fixed paths. Only
  intentional read-only OS probes use real locations, found through Windows APIs.
- Substitute machine state: `FocusFixture`, `ClipboardFixture`,
  `PointerFixture`/`ModifierFixture`, `StyleFixture` (DPI, theme, Shell
  settings), `UiLocaleFixture`, `AnimationClockFixture`, `RepaintFixture`.
- Use real Windows paths: production handlers, Shell APIs, `SHCNF_FLUSH`
  deliveries. No manufactured messages or artificial results.
- Observe only this process (`Regression::Activation::Capture()`, private
  desktops for real popups).

**Judge an outcome once its work has completed.** Never poll for the outcome
itself (`Eventually(outcome, 30000)` turns every wrong result into a stall).
- Synchronous calls (`IFileOperation`, `SetNameOf`, verbs with
  `CMIC_MASK_FLAG_NO_UI`) have finished when they return.
- A change in an expanded folder or Miller column: change the file, then call
  `live.Changed()`. Never send a report for it; the mod must see it itself.
- For a test about a report itself, deliver it with `SHChangeNotify(..., SHCNF_FLUSH)`, wait
  only for the mod's completion state (`Live::Settled`), then check once.
- Emulate known instants with `AnimationClockFixture` or a due time; don't
  wait them out. Assert "still animating" only at a held clock instant.
- Assertions never depend on elapsed time; print timings as `PROFILE`.

**Serial only for machine-wide state:** `SERIAL(Regression::InputDesktop |
Clipboard | SystemSettings | QuietCpu | RecycleBin | ShellUndo)`. This is enforced: an
undeclared claim or an unused declaration fails the test. If a test fails only
in parallel, find and isolate the shared state; don't declare Serial.

Wrap loops in `Regression::Scope scope("view=List dpi=144")`. Its text is
attached to failures.

**Options:** a new or changed option needs an `OptionCatalog` entry, an effect
assertion against an independent expectation (pixels, DPI arithmetic,
DirectWrite measurement, never the mod's helpers) and an
`OptionEffects::kCoverage` entry. The live sweep takes values from the schema.

## What tests establish

Tests never install the mod or inject into Explorer. They are component checks
in private offscreen windows. They do not measure live Explorer latency,
hardware input behavior or displayed frame rates; CPU submission timings are
not monitor frames. Confirm those in Explorer, with logs or ETW/WPA.

Sharded builds compile each shard with only its tests' headers
(`regression-shards.ps1`). A header that uses another header's helpers needs
nothing extra: names it uses are found. A test that starts another entry
writes its name literally (`--test name`), or runs only itself.
