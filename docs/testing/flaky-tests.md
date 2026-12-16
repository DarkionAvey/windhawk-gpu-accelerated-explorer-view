# Flaky tests

Regressions that fail because of the machine's state rather than the mod. The
build reads the list from [tests/flaky-tests.txt](../../tests/flaky-tests.txt).

## How the build treats them

When a release build fails only on listed tests, it runs them once against the
published `latest.cpp`:

- **Fails there too:** `RESTART NEEDED`. Restart Windows and build again.
- **Passes there:** `DRAFT REGRESSION`. Treat it as a bug in the draft.
- **Cannot check** (the published version does not compile the current tests,
  or another test fails): no verdict.

The build stays failed and publishes nothing; the draft's test is not retried.
The verdict is also in `build-report.json` as `FlakyCheck`.

List a test only after it has also failed on a published version. Remove it
once its cause is fixed.

## Listed tests

| Test | Symptom | Evidence |
|---|---|---|
| `created-item-rename` (command-bar route) | The rename field opens, then is cancelled. | Parallel load only. The mod logs `field no longer valid: <reason>`. |
| `pane-resize-presentation-grid` | The hidden overlay is re-shown before standby. | Parallel load only; the test prints re-show stacks. |
| `inline-dirs-live-clipboard-commands` | Intermittent. | Seen once. |
| `icon-queue-isolation` | Intermittent. | Seen once. |
| `graphics-isolation` | Identical text in different columns loses its geometry variants. | Intermittent across versions (1.1.28 draft: failed once, passed on the next full run). |
| `miller-rename-open-column` | After the test passes, a handle on the fixture root (access `0x00100081`, most likely the Shell's change watch) stays open and cleanup fails. | Parallel load only. Fails on 1.1.33 too (2 of 4 loaded runs), on 1.1.34 2 of 4. Cause not found. |
| `inline-dirs-live-parity-undo` | Undo puts the old name back on disk, but the row keeps the new name ("Undo restored the name but not the row", `zeta.txt` case). | Fails alone on the published 1.1.39 (`latest.cpp`) 3 of 3 runs and on every 1.1.40 commit, on 2026-12-11; it passed on 1.1.39 earlier that day. Uses the Shell's Undo history, which the whole user session shares. Cause not found. |

## Resolved

- `new-item-edit-request` (1.1.26): not machine state. Explorer's own view kept
  a directory handle after the test asked it to refresh the open folder just
  before closing it. See [probes/shell/new-item-directory-handle.md](../probes/shell/new-item-directory-handle.md).
