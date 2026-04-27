# How Script Detection Works

> This document explains Decoder's `scripts` directory from scratch.
> Target audience: C developers who know what Unicode scripts are, but want
> to understand how UAX #24 lookup, ScriptExtensions, and run segmentation
> are implemented in this codebase.

## What Problem This Directory Solves

Unicode assigns every code point a primary script (Latin, Greek, Devanagari,
…) plus a set of **script extensions** for code points used by more than one
script. Higher-level tasks then build on those properties:

- "Which script is this character?" — UAX #24 lookup.
- "Which scripts can this character validly belong to?" — ScriptExtensions.
- "Where does the Greek run end and the Latin run begin?" — run segmentation.
- "Is this string mixed-script?" — string-level analysis.
- "What region does this script belong to?" — informal taxonomy.

This directory is the engine behind the public API in
[`include/script.h`](../../../include/script.h).

## File Layout

```text
src/algorithms/scripts/
  metadata.c        -- names, descriptions, family taxonomy, info struct
  classification.c  -- one-line predicates (is_latin, is_greek, ...)
  bulk.c            -- array-oriented lookup + mixed-script detection
  extensions.c      -- ScriptExtensions multi-script lookup
  runs.c            -- UAX #24 run segmentation with Common/Inherited rules
  analysis.c        -- string-level helpers built on run detection
  unification.c     -- runtime range manager (separate from UCD lookup)
  scripts_internal.h -- shared inline two-stage lookup helpers
  README.md
```

## 1. `scripts_internal.h` — The Lookup Primitive

The fast path is a two-stage table:

```text
ASCII (cp < 128)          -> ascii_script_table[cp]
non-ASCII                  -> stage1[cp >> 8] -> binary search in script_ranges
```

`scripts_get_fast()` performs that walk inline. Every other file in the
directory ultimately calls into it (or the simpler `scripts_lookup_codepoint`)
when it needs a script value.

The generated tables come from `Scripts.txt` via
`scripts/generate_scripts_lut.py`.

## 2. `classification.c` — One-Liner Predicates

```text
decoder_is_latin(cp)
decoder_is_cyrillic(cp)
decoder_is_arabic(cp)
...
```

Each predicate is `get_script(cp) == DECODER_SCRIPT_X`. They exist for
ergonomic call-site readability; you can always inline the comparison
yourself.

## 3. `bulk.c` — Array-Oriented Lookup

Two helpers:

- `detect_scripts_bulk()` writes the script of every input code point into
  a parallel output array — one walk over the ranges per code point, but the
  inner lookup is the inline binary search from `scripts_internal.h`.
- `is_script_mixed_bulk()` is an early-exit scan: returns true as soon as
  it sees two distinct scripts (ignoring Common and Inherited).

Both are intended for tools that touch large UTF-32 arrays.

## 4. `extensions.c` — When One Script Isn't Enough

Some code points are valid in multiple scripts. UAX #24 captures that with
the `Script_Extensions` property in `ScriptExtensions.txt`.

`get_script_extensions()` looks up the matching `script_extensions_data[]`
entry and returns:

- a heap-allocated `script_extensions_t` containing the list, or
- a single-element list mirroring `get_script(cp)` when no extensions exist.

The caller releases it with `script_extensions_free()`.

## 5. `runs.c` — UAX #24 Run Segmentation

A "script run" is a maximal contiguous span of code points that all resolve
to the same script under UAX #24. The tricky part is that:

- `COMMON` characters absorb into the preceding run (digits, punctuation).
- `INHERITED` characters take the script of their base (combining marks).
- A combining mark must inherit even if the base is COMMON.

`detect_script_runs()` walks the input once, with two helpers:

- `resolve_script_for_character()` returns the effective script for a
  single code point given the previous run's script.
- The run list grows in a doubling-capacity buffer.

Output is a heap-allocated `script_runs_t`; release with
`script_runs_free()`.

## 6. `analysis.c` — Stringy Sugar Over Runs

```text
is_script_mixed(text, len)  -- reuses run detection, counts non-implicit runs
get_primary_script(text)    -- returns the script of the longest run
count_scripts(text, len)    -- returns the number of distinct script runs
```

These exist because callers usually want one of those questions answered, not
the raw run array.

## 7. `metadata.c` — Names, Descriptions, Families

Two roles:

- **Static name/description tables** (`script_names[]`, `script_descriptions[]`)
  generated from UCD data — exposed via `get_script_name()` and
  `get_script_description()`.
- **Informal regional taxonomy** — `get_script_family()` is a hand-curated
  switch over `decoder_script_t` mapping each script to one of nine regions
  (African, European, East Asian, …). The enum is documented in
  [`include/types.h`](../../../include/types.h).

The exhaustive switch is intentional: when a new script enum value appears,
`-Wswitch` flags the omission so the taxonomy stays in sync.

`get_script_info()` aggregates a wider set of properties — bidirectional,
joining-behaviour, syllabic, has-case-mapping, historical — into a single
struct used by reporting tools.

## 8. `unification.c` — Runtime Range Manager

This file does **not** participate in `decoder_get_script()`. It is a
separate, mutable in-memory tool for callers that need to:

- combine UCD ranges with legacy or domain-specific labels,
- detect overlaps between competing definitions,
- arbitrate by priority (`PRIMARY < SECONDARY < LEGACY`, with
  `ucd_authoritative` as a tie-breaker),
- find gaps in coverage.

Storage is a doubling-capacity dynamic array of `decoder_script_range_t`.
Conflict detection is a straightforward O(n²) pairwise scan; gap detection
sorts a windowed copy, merges adjacent intervals, then walks the requested
range emitting uncovered spans.

Designed for diagnostic and tooling workloads, not for hot paths.

## Public API Mapping

Public declarations live in [`include/script.h`](../../../include/script.h)
and the wrappers are in [`src/core/properties.c`](../../core/properties.c)
and [`src/api/security.c`](../../api/security.c).

- `decoder_get_script()` → `get_script()` (via the inline two-stage lookup)
- `decoder_get_script_name()` → `get_script_name()`
- `decoder_get_script_description()` → `get_script_description()`
- `decoder_get_script_family*()` → `get_script_family*()` from `metadata.c`
- `decoder_is_latin()` / `_cyrillic()` / … → `classification.c`
- `decoder_count_scripts()` / `decoder_is_mixed_script()` /
  `decoder_get_primary_script()` → `analysis.c`
- `decoder_detect_script_runs()` → `runs.c`
- `decoder_script_unification_*()` → `unification.c`

## Minimal Mental Model

```text
scripts_internal.h   -- "what script is this code point?"
classification.c     -- one-liners over the answer
bulk.c               -- array-oriented variants
extensions.c         -- multi-script case
runs.c               -- where do runs start/end?
analysis.c           -- string-level questions over runs
metadata.c           -- names, descriptions, regional families
unification.c        -- runtime tool, separate engine
```

That is the script architecture in this repo.
