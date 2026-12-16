# Windhawk platform facts

What the mod relies on from Windhawk and its toolchain, with the evidence.

## Architecture

- `@architecture x86-64` targets native ARM64 for an Explorer-only mod on
  ARM64 devices ([Windhawk wiki](https://github.com/ramensoftware/windhawk/wiki/Creating-a-new-mod#architecture));
  `amd64` would narrow it.
- x86 intrinsics (`emmintrin.h`, SSE2 blocks) must be guarded with
  `__x86_64__ || _M_X64`. An unguarded include stopped every ARM64 CI build
  (1.0.4); the later errors were a cascade. The build now compiles ARM64
  first and fails without matching ARM64 host libraries.

## Lifetime

- Hooks are applied early: late hook application is documented as very slow,
  and native suppression must cover the first layout. See
  [mod lifetime](https://github.com/ramensoftware/windhawk/wiki/Mod-lifetime)
  and [process shutdown](https://github.com/ramensoftware/windhawk/wiki/Global-objects-and-process-shutdown).
- Globals holding COM objects need `clang::no_destroy` plus an explicit
  release on unload; process exit must not run their destructors.
- Teardown order: close admission, join observers, retire overlays on their
  own threads, unhook, drain API callbacks, then drain registrations and tab
  workers before shared modules and factories are released.
- Windhawk loads and unloads mods on one thread per process. A stuck unload
  (for example a callback drain waiting on a menu object that DefView holds
  until `CleanupAfterContextMenu`) keeps every newer mod version out of that
  Explorer until it restarts.

## Symbol hooks and the submission checker

- Windhawk's `.github/extract_mod_symbols.py` reads only literal
  `WindhawkUtils::SYMBOL_HOOK name[] = { ... };` arrays whose module is named
  by the array or a comment above it. Hooks built at run time (a
  `std::vector<SYMBOL_HOOK>`) give "Unsupported symbol blocks" and hold the
  pull request for manual review.
- Windhawk's symbol cache keeps only the last list per module, so several
  `HookSymbols` calls on one module defeat it. Use one literal array and one
  call per module (1.2.2).
- Do not call through a hooked `this` pointer assuming a base-class layout
  (for example treating `CDefView*` as `IShellView*`). Identify objects by
  comparing pointer values (1.2.3).
