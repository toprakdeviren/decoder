# Platform Layer

`src/platform` hosts the low-level execution layer shared by the Unicode
algorithms. It is intentionally narrow: this directory owns CPU feature
detection, runtime SIMD dispatch, cross-backend helper utilities, and the
portable scalar fallbacks used when no platform-specific backend is active.

## File Map

- `simd.h`: public SIMD-facing API used by higher-level algorithms.
- `simd.c`: runtime dispatch, backend selection, init/cleanup, and aligned
  allocation helpers.
- `simd_internal.h`: shared internal declarations for platform backends.
- `simd_generic.c`: scalar fallback implementations plus shared lookup helpers.
- `simd_utils.c`: bulk lookup helpers, threshold checks, and CPU feature
  detection.
- `simd_sse2.c`: x86 SSE2 / SSSE3 implementations.
- `simd_avx2.c`: x86 AVX2 implementations.
- `simd_neon.c`: ARM64 NEON implementations.
- `simd_wasm.c`: WebAssembly SIMD128 implementations.

## Maintenance Notes

- Keep the public contract conservative. The algorithm layer depends on these
  functions being safe for `NULL` + empty-input edge cases and on aligned
  allocation working for arbitrary sizes, not only `aligned_alloc()`-style
  size multiples.
- `simd_cleanup()` is a reset hook, not a destructor for process-wide state.
  After cleanup, dispatch metadata is cleared until `simd_init()` runs again.
- Avoid putting Unicode property policy in this layer. Platform code should
  stay focused on execution strategy, generic helpers, and backend dispatch.
- If you add a backend-specific optimization, keep the generic implementation
  as the behavioral reference and verify tail handling separately.

## Verification

Run the focused platform checks after edits:

```bash
make inspect-fixlist DIR=src/platform SEVERITIES=error,warning
make test_simd_correctness
make test_simd_optimizations
```

If the local `compile_commands.json` is stale, refresh it before broader static
analysis runs:

```bash
make compile-commands
```
