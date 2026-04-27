# Security

Internal implementation of Decoder's UTS #39 security features from
[`include/security.h`](../../../include/security.h). The module covers
confusable detection, skeleton computation, identifier validation,
restriction-level checks, mixed-number/invisible-character detection, and
high-level safety predicates.

## File map

- `core.c`: scanner lifecycle (`security_scanner_*`) plus high-level safety
  helpers (`is_safe_identifier`, `is_safe_filename`, `is_safe_url`). Pulls
  together skeleton, confusable, and restriction-level checks.
- `confusables.c`: confusable-mapping lookup against
  `lut_uts39_confusables.h`. Resolves single-codepoint and prototype-pool
  (multi-character) targets and decodes mapping types.
- `skeleton.c`: UTS #39 §4 skeleton algorithm. Maps each code point to its
  skeleton form and answers "are these two strings confusable?" via skeleton
  equality.
- `checks.c`: low-level character predicates (restricted, invisible,
  control, surrogate, private use) and aggregated policy checks
  (mixed-numbers detection, restriction-level classification).
- `simd.c`: vectorisable batch helpers — confusable detection, invisible
  scanning, batched skeleton mapping. Falls back to scalar when SIMD is not
  available.
- `security_internal.h`: shared declarations including
  `lookup_confusable()` (hash with linear probing) and the
  `security_scanner_t` definition.
- `WALKTHROUGH.md`: developer-oriented explanation of how the UTS #39
  pieces fit together.

## Walkthrough

For a narrative, file-by-file explanation of the implementation, start with
[`WALKTHROUGH.md`](./WALKTHROUGH.md).

## Public contract notes

- `decoder_get_skeleton()` always returns the same UTF-32 sequence for any
  input that compares equal under skeleton — no SIMD or fast path may
  return a different skeleton.
- `decoder_check_confusables()` and `_with_options()` use the same
  underlying lookup table; the options variant adds policy filters
  (whole-script, mixed-script-only).
- `decoder_is_suspicious()`, `decoder_is_spoofable()`, and
  `decoder_is_highly_spoofable()` are progressively stricter. A string can
  be merely suspicious without being spoofable.
- `decoder_sanitize()` produces an output buffer that is safe to display
  per the configured policy. Callers must not assume it preserves length.
- The confusable LUT is large (~6500 entries plus a multi-character
  prototype pool). Reflect any UCD upgrade in
  `scripts/generate_confusables.py`.

## Maintenance notes

- Keep this directory aligned with [`include/security.h`](../../../include/security.h)
  and [`src/internal/security.h`](../../../src/internal/security.h).
- The skeleton algorithm and confusable lookup must stay in sync —
  changing one without the other breaks symmetry.
- Restriction levels follow UTS #39 §5; before changing thresholds,
  review the table there.

## Validation

```bash
make test-public-api
make test_confusables
make test_confusables_lut
```
