# Developer documentation

Technical notes for the mod's developers. User documentation is the root
[README.md](../README.md); release notes are in [CHANGELOG.md](../CHANGELOG.md).

| Folder | What is in it |
|---|---|
| [todo/](todo/TODO.md) | Open work: bugs, deferred designs, audit residuals, performance ideas, with their logs |
| [probes/](probes) | Measured facts about Explorer, the Shell, Windhawk and performance that the code relies on |
| [design/](design) | How current features work and why |
| [testing/](testing) | Test catalog, flaky tests, parity tests and test history |

## todo

- [TODO.md](todo/TODO.md): the main list. Start here.
- [stuck-winui-popup.md](todo/stuck-winui-popup.md), [worker-failure-recovery.md](todo/worker-failure-recovery.md)

## probes

- **explorer/**: [context menu hosting](probes/explorer/context-menu-hosting.md),
  [item or folder menu decision](probes/explorer/context-menu-item-or-folder-decision.md),
  [empty-space menu, Sort/Group, status count](probes/explorer/empty-space-menu-sort-group-status-count.md),
  [folder placement under Sort by](probes/explorer/folder-placement-under-sort.md),
  [command bar New button](probes/explorer/command-bar-new-button.md),
  [New in Miller columns](probes/explorer/miller-new-menu.md),
  [divider colors](probes/explorer/divider-colors.md)
- **shell/**: [selection and item identity](probes/shell/selection-and-item-identity.md),
  [icons, thumbnails, previews](probes/shell/icons-thumbnails-and-previews.md),
  [Size column and drag images](probes/shell/size-column-and-drag-images.md),
  [long paths](probes/shell/long-paths.md),
  [native multiple rename](probes/shell/native-multiple-rename-editor.md),
  [invalid handles under tracing](probes/shell/multiple-rename-invalid-handles.md),
  [New item directory handle](probes/shell/new-item-directory-handle.md)
- **windhawk/**: [platform facts](probes/windhawk/platform-facts.md) (ARM64, lifetime, symbol hooks)
- **performance/**: [VRAM](probes/performance/vram-reduction.md),
  [click to folder latency](probes/performance/click-to-folder-latency.md),
  [expanded folder re-sort](probes/performance/expanded-folder-resort.md),
  [`[GPU audit]` log probes](probes/performance/audit-log-probes.md),
  [gradient dithering](probes/performance/gradient-dithering/README.md),
  [listing preprocessing](probes/performance/preprocessing/baseline.md),
  [type to select](probes/performance/type-search/word-scanning.md)

Measurements are offscreen component or CPU submission figures unless a
document says it measured live Explorer.

## design

- Expanded folders and Miller columns: [original plan](design/inline-folder-trees-plan.md),
  [List mode columns](design/miller-columns-list-mode.md),
  [architecture](design/miller-columns-architecture.md),
  [file change tracking](design/file-change-tracking.md),
  [grouped row placement and motion](design/grouped-row-placement-and-motion.md),
  [special locations](design/special-locations.md),
  [case-sensitive folders](design/case-sensitive-folders.md)
- [Where New creates](design/new-item-target.md),
  [folder content previews](design/folder-content-previews.md),
  [zoom gesture view steps](design/zoom-gesture-view-steps.md),
  [hover during a blocked navigation](design/hover-input-off-explorer-thread.md),
  [theme variables](design/theme-variables.md)

## Writing here

Name a document by its content, not by the mod version. Put measured facts in
`probes/`, open work in `todo/TODO.md` (and remove it when done), and test
documentation in `testing/`. Raw logs go in `todo/logs/` (not committed).
