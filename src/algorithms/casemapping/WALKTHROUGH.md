# How Unicode Case Mapping Works

> This document explains Decoder's `casemapping` directory from scratch.
> Target audience: C developers who know basic Unicode concepts and want to
> see how simple mappings, full mappings, case folding, and locale-specific
> exceptions fit together in this codebase.

## What Problem This Directory Solves

Unicode case conversion is not just:

```c
if ('a' <= c && c <= 'z') c -= 32;
```

Real Unicode case handling has to deal with:

- non-ASCII scripts
- one-to-many mappings like `ß -> SS`
- case folding, which is not identical to lowercasing
- context-sensitive rules like Greek final sigma
- locale-sensitive rules like Turkish / Azerbaijani dotted and dotless `I`

This directory is the internal engine behind the public API in
[`include/case.h`](../../../include/case.h).

## The Three Levels Of The Module

The easiest way to understand the directory is to split it into three layers.

### 1. Mapping Lookup

Given one code point:

- what is its uppercase?
- what is its lowercase?
- does it expand to multiple code points?
- what is its fold mapping?

That layer lives mostly in:

- `core.c`
- `chars.c`

### 2. Context / Locale Overrides

Some mappings depend on surrounding text or locale:

- Greek sigma lowercases differently at word-final position
- Turkic `I/İ/ı/i` rules depend on locale

That logic lives in:

- `context.c`

### 3. Whole-String Assembly

Given a UTF-32 string:

- walk code point by code point
- choose the right mapping
- append 1 or more output code points
- respect buffer limits

That layer lives in:

- `strings.c`
- `folding.c`
- `utf8.c`

## File Layout

```text
src/algorithms/casemapping/
  core.c        -- table lookup and ASCII-range helpers
  chars.c       -- single-codepoint mapping and full mapping extraction
  context.c     -- Greek sigma + Turkic locale rules
  strings.c     -- UTF-32 string assembly and titlecasing
  folding.c     -- full case folding and insensitive comparison
  utf8.c        -- legacy internal UTF-8 helpers
  converter.c   -- small internal converter object helpers
  properties.c  -- derived changes_when_* predicates
  utils.h       -- shared declarations
  README.md     -- short maintenance-oriented overview
```

## 1. `core.c` -- Fast Mapping Lookup

This file is the bridge between generated case tables and the rest of the
module.

Main entry points:

- `lookup_case_mapping()`
- `get_case_mapping_fast()`
- `is_ascii_case_range()`
- `classify()`

### ASCII Fast Path

ASCII is handled with direct arrays:

- `ascii_to_upper`
- `ascii_to_lower`
- `ascii_to_title`
- `ascii_to_fold`

So ASCII case conversion is basically table lookup with no search.

### Non-ASCII Lookup

Non-ASCII mappings go through a generated hash table.

The important design point is:

- higher layers do not want to know whether a mapping came from ASCII tables
  or generated Unicode data
- `get_case_mapping_fast()` hides that distinction and always returns one
  unified `case_mapping_t`

That makes the rest of the module much simpler.

## 2. `chars.c` -- One Code Point At A Time

This file builds the public single-codepoint semantics on top of the mapping
records returned by `core.c`.

Main entry points:

- `to_upper()`
- `to_lower()`
- `to_title()`
- `case_fold_char()`
- `get_upper_mapping()`
- `get_lower_mapping()`
- `get_title_mapping()`
- `get_fold_mapping()`

### Simple vs Full Mapping

Important distinction:

- simple APIs return one code point
- full APIs may return multiple code points

Example:

```text
U+00DF LATIN SMALL LETTER SHARP S
```

Uppercase may expand to:

```text
S S
```

So:

- `to_upper(cp)` returns the first code point of that mapping
- `get_upper_mapping(cp, ...)` materializes the full sequence

That is why the public API has both simple and `_full` variants.

### Multi-Character Mapping Storage

Some mapping values are stored inline as one code point.
Others are stored as:

- a flag bit
- a length
- an offset into `case_mapping_pool`

`chars.c` decodes that representation and turns it into real output code
points.

## 3. `context.c` -- The Exceptional Rules

Most case conversion is table-driven. This file exists for the exceptions.

### Turkic I Rules

In Turkish / Azerbaijani:

- `i` uppercases to `İ`
- `ı` uppercases to `I`
- `I` lowercases to `ı`
- `İ` lowercases to `i`

That cannot be represented by a single default mapping for every locale, so
this file adds locale-aware override helpers:

- `get_upper_mapping_locale()`
- `get_lower_mapping_context()`

### Greek Final Sigma

Greek capital sigma `Σ` lowercases differently depending on context:

- word-final -> `ς`
- otherwise  -> `σ`

So the lowercasing path has to inspect surrounding characters and ask:

- is there a cased letter before?
- is there a cased letter after, skipping case-ignorable characters?

That logic is also centralized here.

### Why This File Matters

Without `context.c`, the string APIs would either:

- be forced to special-case Greek/Turkic logic inline everywhere
- or silently produce wrong results for those cases

This file keeps the rare but important rules in one place.

## 4. `strings.c` -- Building Whole UTF-32 Outputs

This is where single-codepoint mappings become whole-string APIs.

Main entry points:

- `to_upper_string()`
- `to_lower_string()`
- `to_title_string()`
- `to_upper_string_locale()`
- `to_lower_string_locale()`

### Why A Separate File Exists

Whole-string conversion has its own problems:

- one input code point may write multiple output code points
- titlecasing needs word boundaries
- locale/context-sensitive paths may need to inspect the whole string
- buffer accounting must stay exact

That is more than "just loop over code points".

### Titlecasing

Titlecasing is especially interesting.

The code:

1. segments the input with the word iterator
2. finds the first cased character in each segment
3. titlecases that one
4. lowercases the rest of the segment

So titlecasing is not just uppercase-the-first-byte. It is driven by Unicode
word boundaries.

### Locale Paths

Locale-aware string functions take one of two routes:

- no special context needed -> fast append path
- context-sensitive characters present -> delegate to `context.c`

That avoids paying the slow path on strings that do not need it.

## 5. `folding.c` -- Case Folding And Equality

Case folding is for comparison and normalization of identifiers / search keys.
It is not the same thing as lowercasing.

Main entry points:

- `case_fold()`
- `case_fold_locale()`
- `compare_case_insensitive()`
- `equal_case_insensitive()`

### Why Folding Is Separate

Case folding has its own table (`CaseFolding.txt`) and its own semantics.

Examples:

- fold mappings may expand
- locale-aware Turkic folding matters
- equality is best defined by folding both sides, then comparing the results

So keeping folding in its own file makes the module easier to reason about.

### Comparison Strategy

`compare_case_insensitive()` does this:

1. fold string A into a temporary buffer
2. fold string B into a temporary buffer
3. compare folded outputs lexicographically

That makes the equality helper trivial:

```text
equal iff compare == 0
```

## 6. `properties.c` -- Derived Predicates

This file is intentionally small.

Its job is to answer:

- `changes_when_uppercased()`
- `changes_when_lowercased()`
- `changes_when_titlecased()`
- `changes_when_case_folded()`

These are wrappers over the real mapping functions, but they belong in their
own file because they are part of the public API surface.

## 7. `utf8.c` -- Byte-Oriented Helpers

The public UTF-8 case APIs are exposed through the higher wrapper layer in
`src/core/case.c`, but this file still contains the lower-level mechanics.

It does the standard bridge:

```text
UTF-8 bytes
   |
   v
decode one scalar
   |
   v
apply UTF-32 mapping logic
   |
   v
encode mapped scalars back to UTF-8
```

This file is intentionally conservative and not the main public surface.
It exists so the byte-oriented path can reuse the same Unicode mapping logic
instead of inventing a second implementation.

## 8. `converter.c` -- Small Legacy Utility Layer

`converter.c` is not the star of the module.

It provides a tiny heap-allocated `case_converter_t` object so old internal
call sites can bundle:

- mode
- locale
- full-folding preference

into one struct.

Think of it as compatibility glue, not the main architecture.

## Public API Mapping

The public declarations live in [`include/case.h`](../../../include/case.h).

Rough mapping:

- `decoder_to_upper()` / `decoder_to_lower()` / `decoder_to_title()`
  -> `chars.c`
- `decoder_to_*_full()` / `decoder_case_fold_full()`
  -> `chars.c`
- `decoder_string_to_*()` / locale string APIs
  -> `strings.c` + `context.c`
- `decoder_utf8_to_upper()` / `decoder_utf8_to_lower()` / `decoder_utf8_case_fold()`
  -> wrapper layer above the UTF-8 helpers
- `decoder_case_compare()` / `decoder_case_equal()`
  -> `folding.c`
- `decoder_changes_when_*()`
  -> `properties.c`

## Supported Tailoring

Current intentional scope:

- default Unicode full mappings
- Turkish / Azerbaijani dotted and dotless I rules
- Greek final sigma in lowercase/titlecase paths

Other locale enum values still exist, but they fall back to default mappings.
That means the enum surface is wider than the actually specialized behavior.

This is deliberate and should be documented, not hidden.

## Minimal Mental Model

If you want the shortest possible summary:

```text
core.c
  fetch mapping records fast

chars.c
  answer single-codepoint and _full mapping questions

context.c
  handle Greek sigma and Turkic locale exceptions

strings.c
  build whole UTF-32 outputs with buffer accounting

folding.c
  handle case folding and insensitive comparison

utf8.c
  bridge byte input to the same UTF-32 mapping logic
```

That is the casemapping architecture in this repo.
