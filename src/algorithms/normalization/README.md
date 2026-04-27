# Normalization

Internal implementation of Decoder's Unicode normalization support from
`include/normalize.h`. The module provides the UTF-32 normalization engine used
by the public APIs, plus decomposition/composition helpers and optional
SIMD/pipeline entry points.

## File map

- `core.c`: exact normalization checks, quick-check scans, and the main
  decomposition/order/recomposition pipeline.
- `decompose.c`: recursive decomposition and canonical ordering helpers.
- `compose.c`: canonical recomposition and composition-table lookup helpers.
- `lookup.c`: decomposition entry assembly, quick-check classification, and CCC
  lookup.
- `hangul.c`: Hangul syllable typing plus algorithmic Hangul
  decompose/compose helpers.
- `simd.c`: ASCII fast path and internal SIMD-assisted batch entry points.
- `pipeline.c`: optional batch-processing wrapper and performance counters.
- `utils.h`: shared internal declarations.
- `WALKTHROUGH.md`: developer-oriented explanation of how decomposition,
  ordering, recomposition, and quick-check fit together.

## Walkthrough

For a narrative explanation of the implementation, start with
[`WALKTHROUGH.md`](./WALKTHROUGH.md).

## Public contract notes

- `decoder_normalize()` performs a full normalization pass and returns the
  required output length through `dst_len` when the destination buffer is too
  small.
- `decoder_is_normalized()` is an exact check. It uses quick-check data as a
  fast rejection path, then normalizes and compares when needed.
- `decoder_normalize_utf8()` and `decoder_is_normalized_utf8()` are convenience
  wrappers over the UTF-32 engine; they decode UTF-8, run the UTF-32 pipeline,
  and encode the result back to UTF-8.
- `decoder_decompose()` exposes only canonical decompositions. It returns `0`
  when no canonical mapping exists or when the caller-provided buffer is too
  small.
- `decoder_decompose_compat()` returns canonical or compatibility
  decompositions and also returns `0` when the buffer is too small.
- `decoder_can_compose()` only reports recompositions that are valid after
  Unicode composition exclusions are applied.

## Maintenance notes

- Keep this directory aligned with `include/normalize.h` and
  `src/internal/normalization.h`.
- Table-generation changes in `scripts/generate_normalization_tables.py` can
  affect both quick-check behavior and canonical recomposition. Re-run
  normalization conformance after changing the generated data.
- Internal SIMD and pipeline helpers must preserve the same buffer-too-small
  semantics as the core normalization engine.

## Validation

Validated with:

- `make test-public-api`
- `make test-normalization-properties`
- `make test-conformance-normalization`
