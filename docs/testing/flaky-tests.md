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

## Resolved

- `miller-copy-as-path` (23 Dec 2026): the copy was right, but another program
  had the clipboard open when the test read it (`CLIPBRD_E_CANT_OPEN`). The
  test now reads while it holds the clipboard itself.
- `theme-render-tree-branches-*` (23 Dec 2026): under load `SHGetFileInfo` gave
  no icon and the mod kept a softer stand-in; a mod bug (1.2.4). If several
  `theme-render-*` tests time out together, look in the System log for
  DistributedCOM 10010 naming `Windows.Graphics.Capture.Server`: Windows'
  capture service did not start, and every capture waits for it.
- `inline-dirs-live-parity-undo` (23 Dec 2026): the Shell has one Undo stack for
  all processes, so beside other rename tests it undid their rename. It is
  serial now. The lost selection it also showed was a mod bug (1.2.4).
- `new-item-edit-request` (1.1.26): not machine state. Explorer's own view kept
  a directory handle after the test asked it to refresh the open folder just
  before closing it. See [probes/shell/new-item-directory-handle.md](../probes/shell/new-item-directory-handle.md).
