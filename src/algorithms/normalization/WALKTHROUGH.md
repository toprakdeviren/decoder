# How Unicode Normalization Works

> This document explains Decoder's `normalization` directory from scratch.
> Target audience: C developers who know what UTF-8/UTF-32 are, but want to
> understand how NFC/NFD/NFKC/NFKD are implemented in this codebase.

## What Problem This Directory Solves

Unicode lets the same user-visible text exist in multiple binary forms.

Example:

```text
U+00C1                  "Á"
U+0041 U+0301           "A" + COMBINING ACUTE ACCENT
```

These look the same, but the raw code point sequences differ.

Normalization gives us stable forms:

- `NFD`: canonical decomposition
- `NFC`: canonical decomposition + canonical composition
- `NFKD`: compatibility decomposition
- `NFKC`: compatibility decomposition + canonical composition

This directory is the internal UTF-32 engine behind the public API in
[`include/normalize.h`](../../../include/normalize.h).

## The Core Pipeline

For most normalization work, the engine does this:

```text
input code points
   |
   v
decompose each code point
   |
   v
canonically order combining marks
   |
   +----> stop here for NFD / NFKD
   |
   v
recompose legal starter + mark pairs
   |
   v
NFC / NFKC output
```

That is the whole mental model.

## File Layout

```text
src/algorithms/normalization/
  core.c       -- main engine, quick-check, exact check
  decompose.c  -- recursive decomposition + canonical ordering
  compose.c    -- canonical recomposition
  lookup.c     -- generated table access + CCC + quick-check helpers
  hangul.c     -- algorithmic Hangul decomposition/composition
  simd.c       -- ASCII fast path + SIMD-aware routing
  pipeline.c   -- optional batch wrapper + perf stats
  utils.h      -- shared declarations
  README.md    -- short maintenance-oriented overview
```

Why split it this way?

- `core.c` stays focused on orchestration
- `lookup.c` stays focused on generated Unicode data
- `decompose.c` and `compose.c` stay focused on the two halves of the
  normalization algorithm
- `hangul.c` isolates the arithmetic Hangul special case
- `simd.c` and `pipeline.c` stay optional and performance-oriented

## 1. `lookup.c` -- Turning Generated Tables Into Engine Primitives

Generated LUT files contain the raw Unicode data, but the engine wants helpers
such as:

- "does this code point decompose?"
- "what is its CCC?"
- "can these two code points compose?"
- "what is the quick-check class?"

That translation layer lives here.

Important entry points:

- `find_decomposition()`
- `find_composition()`
- `get_quick_check()`
- `get_ccc()`
- `normalization_requires_decomposition()`

### CCC Lookup

Canonical Combining Class controls ordering.

Example:

```text
starter + mark1 + mark2
```

If `mark2` has smaller CCC than `mark1`, they must be reordered during
normalization.

`get_ccc()` provides that value. It has a hot fast path for the common U+0300
combining-mark range and falls back to a range-table search outside that band.

## 2. `decompose.c` -- Expanding Code Points

Decomposition is recursive.

Example intuition:

```text
one code point
   |
   v
may expand to 1..N code points
```

`recursive_decompose()` walks that tree until it reaches code points that no
longer decompose for the requested form.

Important nuance:

- `NFD` / `NFC` use only canonical decomposition
- `NFKD` / `NFKC` also use compatibility decomposition

### Canonical Ordering

After decomposition, combining marks must be sorted by CCC within each
non-starter run.

That happens in `canonical_ordering()`.

The algorithm does not globally sort the whole string. It only sorts the short
window between two starters, because starters act as barriers.

That is why the code uses insertion sort: those windows are usually tiny.

## 3. `compose.c` -- Folding Back To NFC / NFKC

If the target form requires composition, the engine runs `recompose()`.

The recomposition walk keeps one key piece of state:

- the last starter that may still absorb following marks

For each next code point, it asks:

```text
Can current starter + this code point compose?
Is the composition blocked by an intervening mark?
```

If yes, the starter is replaced in place by the combined code point.
If not, the code point is appended to the result buffer.

### The Blocking Rule

Unicode composition is not "merge whenever possible".
A mark can be blocked if an intervening mark has CCC greater than or equal to
the candidate's CCC.

That is why recomposition still needs CCC lookups even after canonical
ordering.

### Composition Data

Two composition paths exist:

- Hangul composition is arithmetic
- everything else goes through generated composition data

`get_composition()` is the generic table lookup helper.

## 4. `hangul.c` -- The Arithmetic Special Case

Hangul is special because modern Hangul syllables can be decomposed and
recomposed without a giant lookup table.

The file exposes:

- `get_hangul_type()`
- `decompose_hangul()`
- `compose_hangul()`

This is why the normalization engine can treat Hangul efficiently without
storing explicit decomposition entries for every modern syllable.

## 5. `core.c` -- The Real Engine

This is the file that ties everything together.

Main entry points:

- `quick_check()`
- `is_normalized()`
- `normalize_with_workspace()`
- `normalize()`
- `normalize_advanced()`

### Quick Check

Quick-check is the cheap question:

```text
Can we prove this text is normalized without fully normalizing it?
```

Possible answers:

- `QC_YES`
- `QC_NO`
- `QC_MAYBE`

`scan_normalization()` combines:

- per-codepoint quick-check values
- CCC ordering checks
- possible recomposition opportunities

So it catches not only obvious decomposable code points, but also sequence
problems such as out-of-order combining marks.

### Exact Check

`is_normalized()` does not trust quick-check alone.

Its flow is:

1. ASCII fast path
2. quick rejection scan
3. full normalize + compare when needed

That is why the public exact predicate is correct even for `QC_MAYBE` cases.

### The Workspace-Based Engine

`normalize_with_workspace()` is the real UTF-32 normalizer.

It uses the thread workspace to avoid heap allocation on every call.

Its rough flow:

```text
for each input code point:
  decompose into temp buffer
  if temp buffer is large and we hit a safe chunk boundary:
    canonical-order temp buffer
    optionally recompose it
    flush to output

flush remaining temp buffer
```

Why chunk at all?

Because decomposition can expand the text a lot, and large inputs should not
force one ever-growing temporary buffer if we can safely flush partial work.

### Safe Chunk Boundaries

The engine only flushes at code points considered safe chunk boundaries.
Those are chosen conservatively in `utils.h`.

The idea is simple:

- do not cut through a sequence where later code points could affect ordering
  or composition
- do flush when the current point is stable enough

## 6. `simd.c` -- Practical Fast Paths

Normalization is not fully SIMD-friendly, because decomposition and
recomposition depend on Unicode data and context.

So the SIMD contribution here is intentionally modest:

- detect pure ASCII quickly
- copy ASCII input directly for every normalization form
- route large inputs to a SIMD-aware batch wrapper

If the input is mixed or complex, the code falls back to the same core engine
used by the public API.

This is an important design point:

- fast paths never change semantics
- they only skip work for trivially stable text

## 7. `pipeline.c` -- Batch Wrapper, Not A Separate Engine

`pipeline.c` exists for internal tools and benchmarks.

It lets callers:

- enable / disable optional batch settings
- collect timing and throughput counters
- route batches through ASCII / SIMD / core fallback paths

It does not define a second normalization algorithm.
It is orchestration around the same core engine.

## Public API Mapping

Public declarations are in [`include/normalize.h`](../../../include/normalize.h).

The important mapping is:

- `decoder_normalize()` -> `normalize()`
- `decoder_is_normalized()` -> `is_normalized()`
- `decoder_quick_check()` -> `quick_check()`
- `decoder_normalize_utf8()` -> UTF-8 wrapper around the UTF-32 engine
- `decoder_is_normalized_utf8()` -> UTF-8 wrapper around the exact predicate
- `decoder_decompose()` / `decoder_decompose_compat()` -> lookup/decompose primitives
- `decoder_can_compose()` / `decoder_compose()` -> composition helpers

## Buffer Semantics

One of the easiest places to make normalization code unpleasant is output
buffer behavior.

This module tries to keep that predictable:

- exact engine APIs report required length when the destination is too small
- primitive decomposition helpers return `0` if the provided primitive buffer
  cannot hold the result
- ASCII fast paths preserve the same length semantics as the full engine

The goal is that the caller can reason about "how much output would this have
needed?" without special-casing fast vs slow paths.

## Minimal Mental Model

If you want the shortest possible summary:

```text
lookup.c
  tells us what each code point means for normalization

decompose.c
  expands code points and orders marks

compose.c
  folds ordered sequences back into NFC/NFKC when legal

core.c
  runs the whole pipeline with workspace-backed buffering

hangul.c
  handles Hangul arithmetic special cases

simd.c / pipeline.c
  speed and batching layers, not different semantics
```

That is the normalization architecture in this repo.
