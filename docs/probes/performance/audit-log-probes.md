# 1.1.29 audit performance probes

With the mod's logging option on, `[GPU audit]` lines measure each performance
claim of the 1.1.28 audits before anything is restructured. Format:
`[GPU audit] <probe> hwnd=<tab> <ms> ms a=<n> b=<n>`.

| Probe | Claim | a / b | Claim holds if |
|---|---|---|---|
| `tree.graft` | A child relisting rebuilds the whole row list on the UI thread | root rows / expanded nodes | ms grows with rows and is noticeable (several ms) on child changes |
| `hover.branch` | Hover over a guide walks back and rebuilds the scope even when unchanged | rows walked back / 1 if unchanged | many lines with b=1, large a, non-trivial ms |
| `rename.batch.reconcile` | Batch rename reconciliation is quadratic | Shell Compare calls / results | a near b squared and ms notable |
| `column.fit.trial` then `column.refit` | Auto-fit runs the fitter twice for one decision | columns / 1 if shrink (trial) | a trial with b=1 is followed at once by a refit of similar cost |
| `tree.reopen.demand.repeat` | Reopening a cached tree requests details and icons twice | rows / icon generation | its ms is not negligible on each layout switch |
| `presentation.capture.superseded` | Adjacent requests capture again before the lane used the previous model | replaced sequence / new sequence | many lines, notable ms (only wasted captures are logged) |
| `icons.demand.column` and `[GPU miller] icons demand ... offscreen= keptLower=` | Offscreen Miller columns compete for icons | column / 1 if offscreen | offscreen columns add wants, or keptLower > 0 |

Capture a log while reproducing the scenario in the right column, then
decide per claim. Remove the probes once each claim is settled.

## First capture (2026-12-05)

- Valid: batch rename reconciliation (78 items, 3081 comparisons, 300 ms),
  fixed. Large expanded folder graft (15–22 ms at 17k rows), to do.
- Negligible: hover walk (0.1 ms over 17k rows), reopen repeat (0.65 ms),
  offscreen icon demand (few icons, no priority lost).
- Not exercised: auto-fit trial.
- The first presentation probe matched separate frames that shared a
  message time; replaced by `presentation.capture.superseded`.
