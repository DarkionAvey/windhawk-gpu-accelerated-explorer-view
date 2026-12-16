# Focused regression run speed (1.1.40)

Focused runs (`tests/run-regressions.ps1 -SourceFile <src> -Tests <names>`)
spent nearly all their time compiling. Two changes, both limited to focused
runs; the release gate (`test-mod.bat`, `build.bat`) builds exactly as before.

## Changes

1. **Selection build.** With `-Tests`, `regression-shards.ps1`
   (`-Selection`) generates one shard holding only the selected entries, the
   entries their headers start by name (`--test name`), and the headers all of
   them need, plus the shared core. Other entries stay listed as
   `REGRESSION_ELSEWHERE`, as in a normal shard. One compile instead of four.
2. **Executable cache** (`tests/regression-cache.ps1`). Key: SHA-256 over the
   compiler (path, size, timestamp), the compile arguments (with the forced
   configuration header's text in place of its per-run path), the mod source
   path and bytes, and every `.h`, `.cpp`, `.manifest` in `tests/` plus
   `regression-shards.ps1`. Each cached executable stores its `--list-tests`
   output; a focused run reuses one that holds every requested test and copies
   it into the run's own output folder. Location:
   `%LOCALAPPDATA%\gpu-overlay-regressions\pipeline-cache`, newest 6 keys kept.
   Coverage runs and the release gate neither read nor write it.

Also fixed: a one-element source list was unrolled to a string, so a
single-shard generated build passed `'C'` as the source file.

## Measurements

Single test `theme-variables`, 1.1.40, default `-Jobs`, wall time of the whole
script, machine otherwise idle (no other compiles).

| Run | Wall | Compile |
| --- | ---: | ---: |
| Before (4 shards) | 183 s | 120–134 s per shard, in parallel |
| Selection build, cache empty | 138 s | 94 s |
| Same test again (cache hit) | 39 s | none |
| Different test, `theme-parser-xml` (miss) | 147 s | 101 s |
| Both tests (miss) | 142 s | 94 s |

Of the 39 s on a hit, the gate itself takes about 7 s; the rest is the
existing advisory hook-symbol check that the script waits for at the end, and
PowerShell start-up.

Cache misses happen whenever the selection is not inside an earlier
executable for the same sources. Every source edit changes the key, so in the
edit–test loop the gain is mostly the selection build (183 → ~140 s); a
rerun without edits (flaky check, different order) drops to ~40 s.

## Where a compile goes (`-ftime-trace`, selection shard, -O2)

| Phase | Seconds |
| --- | ---: |
| Whole compile | 105 |
| Front end (parse, sema, instantiation) | 31 |
| Optimizer | 52 (inliner/CGSCC passes 39) |
| Code generation | 21 |
| Link | < 1 |

The back end is 70 % of a compile. The mod alone is most of every shard, so
the front end cannot be split off: test headers include the mod into one
translation unit to reach its internal functions.

Same shard at other levels (two compiles running at once): `-O1` 69 s,
`-O0` 32 s.

## Possible further steps (not done)

- **Focused-only `-O1`**: about 35 s less per miss. It would test different
  code than the release gate (inlining, timing-sensitive tests), so a pass
  would mean less. Only worth it as an explicit opt-in switch.
- **Skip waiting for the hook-symbol check on focused runs**: up to ~30 s of
  each cached run. It is advisory and depends only on the mod source.
- A precompiled header of the system headers would save part of the 31 s
  front end at most; not measured.

## Verification

Full gate (`run-regressions.ps1 -SourceFile 1.1.40.cpp -Diagnostic`, as
`build.ps1` calls it) still builds four shards (111–123 s) and passed
451 / 0 failed / 0 pending in 547 s. The five focused runs above all passed.
