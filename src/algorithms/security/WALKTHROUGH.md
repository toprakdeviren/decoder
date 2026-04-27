# How Security Detection Works

> This document explains Decoder's `security` directory from scratch.
> Target audience: C developers who know what UTS #39 (Unicode Security
> Mechanisms) is, but want to understand how confusables, skeletons, and
> identifier checks are implemented in this codebase.

## What Problem This Directory Solves

Unicode lets visually similar text exist in many distinct binary forms.
That is great for typography and terrible for security: an attacker can
register `pаypal.com` (Cyrillic а) or stash invisible characters in a
filename. UTS #39 defines algorithms to detect those traps.

This module implements:

- **Skeleton computation** — collapse a string to its visual identity.
- **Confusable detection** — "could this be mistaken for that?"
- **Restriction levels** — ASCII-only, single-script, moderately
  restrictive, … per UTS #39 §5.
- **Identifier safety** — start/continue rules per UAX #31.
- **Invisible-character checks** — ZWJ, ZWNJ, soft hyphens, BOM, etc.
- **Mixed-number detection** — Latin digits next to Bengali digits.

The public surface lives in [`include/security.h`](../../../include/security.h);
the wrappers are in [`src/api/security.c`](../../api/security.c).

## File Layout

```text
src/algorithms/security/
  core.c                -- scanner lifecycle + high-level safety predicates
  confusables.c         -- LUT lookup, mapping-type decode
  skeleton.c            -- UTS #39 §4 skeleton algorithm
  checks.c              -- character-level predicates + restriction levels
  simd.c                -- batch / vectorisable helpers
  security_internal.h   -- shared inline lookup + scanner struct
  README.md
```

Why split it this way?

- `confusables.c` and `skeleton.c` own the two halves of the confusable
  story: data lookup vs. algorithmic comparison.
- `checks.c` stays focused on per-character classification (UTS #39 §3.1)
  and the policy aggregation that produces a restriction level.
- `core.c` orchestrates: it owns the scanner type and the public-facing
  "is this safe?" entry points.
- `simd.c` is a pure performance layer; it must not change semantics.

## 1. `security_internal.h` — The Lookup Primitive

The confusable table is a hash with linear probing. `lookup_confusable()`
inlines the probe sequence so every caller pays the same cost.

The table comes from `confusables.txt` via
`scripts/generate_confusables.py`. Entries are
`{source_cp, target_cp_or_pool_offset, mapping_type}` triples. Multi-character
targets (e.g. `m → rn`) live in `confusable_prototype_pool` and are
addressed by offset.

## 2. `confusables.c` — Reading The Table

Two real entry points:

- `find_confusable_mapping(cp)` — single hash probe.
- `get_confusable_mappings(cp)` — returns the full set including
  multi-character expansions.

`decode_confusable_mapping_type()` translates the encoded type byte to one
of `MA` (mutual), `SA` (source → target), or `SL` (locale-specific).

This file is intentionally small: it is the read-only view on the LUT.

## 3. `skeleton.c` — The Heart Of UTS #39 §4

The skeleton algorithm reduces a string to its "visual shape":

```text
for each code point in NFD(input):
  if it has a confusable mapping:
    emit the mapped form
  else:
    emit the code point as-is
```

Two strings are confusable iff their skeletons compare equal. That single
property is the basis for nearly every other security check.

Key entry points:

- `skeleton(input)` — produce the skeleton form.
- `skeletons_are_identical(a, b)` — equality check, often hot.
- `are_confusable_with_skeleton(a, b)` — convenience that builds both
  skeletons first.
- `get_skeleton_mapping(cp)` — exposes the per-codepoint mapping for
  callers that want to walk it themselves.

## 4. `checks.c` — Per-Character Classifiers

The lowest-level, decision-tree predicates:

- `is_restricted_character()` — controls, surrogates, private use,
  noncharacters.
- `is_invisible_character()` — ZWJ/ZWNJ/BOM/soft-hyphen and friends.
- `contains_invisible_characters()` / `contains_mixed_numbers()` —
  string-level scans built on the above.
- `get_restriction_level()` — UTS #39 §5: returns ASCII-only,
  single-script, highly-restrictive, moderately-restrictive,
  minimally-restrictive, or unrestricted.

Restriction-level classification consults the script module; mixed-number
detection consults Unicode general-category and Numeric_Type properties.

## 5. `core.c` — Putting It Together

This file owns:

- `security_scanner_init()` / `_destroy()` — the scanner object that
  bundles options and reusable scratch buffers.
- `security_scan()` — runs the full set of checks against a string and
  fills in a result struct.
- `is_safe_identifier()` / `is_safe_filename()` / `is_safe_url()` —
  policy predicates that compose lower-level checks into a yes/no answer.

The scanner is the entry point most public APIs go through. The "safe X"
predicates are conveniences for callers who do not need full diagnostic
output.

## 6. `simd.c` — The Performance Layer

Three batched helpers:

- `simd_detect_confusables()` — scan an array for any confusable code point.
- `simd_detect_invisible()` — scan for invisible characters.
- `simd_skeleton_batch()` — compute skeletons for a batch of inputs.

If the platform exposes a SIMD intrinsic, it is used; otherwise the same
loops run scalar. The semantic contract is identical to the equivalent
single-input functions in `confusables.c` / `skeleton.c` / `checks.c`.

## Public API Mapping

The public declarations live in
[`include/security.h`](../../../include/security.h). The wrappers in
[`src/api/security.c`](../../api/security.c) cover:

- `decoder_is_confusable()`, `decoder_check_confusables*()`,
  `decoder_get_skeleton()` → confusables/skeleton.
- `decoder_is_suspicious()`, `decoder_is_spoofable()`,
  `decoder_is_highly_spoofable()` → `core.c` policy checks.
- `decoder_is_safe_identifier()`, `_filename()`, `_url()` → `core.c`.
- `decoder_contains_invisible()`, `decoder_contains_mixed_numbers()`
  → `checks.c` aggregations.
- `decoder_sanitize()`, `decoder_find_homoglyphs()` → `core.c` orchestration
  layered on the scanner.

## The Skeleton/Confusable Symmetry

One invariant the test suite enforces: **for any two strings A and B**,

```text
skeletons_are_identical(skeleton(A), skeleton(B))
  <=>
"A and B are confusable per UTS #39"
```

So whenever you change `skeleton.c` you must also re-check `confusables.c`,
and vice versa. The LUT and the algorithm are halves of the same story.

## Minimal Mental Model

```text
confusables.c      -- look up "what is this character mistaken for?"
skeleton.c         -- collapse strings to their visual identity
checks.c           -- classify single characters and short patterns
core.c             -- compose the above into "safe / not safe"
simd.c             -- speed layer, same semantics
```

That is the security architecture in this repo.
