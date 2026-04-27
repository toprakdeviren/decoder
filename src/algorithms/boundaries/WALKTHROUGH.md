# How Boundary Segmentation Works

> This document explains Decoder's `boundaries` directory from scratch.
> Target audience: C developers who know basic Unicode terms and want to see
> how UAX #29 segmentation is organized in this codebase.

## What Problem This Directory Solves

Given a UTF-32 code point array, the boundary engine answers questions like:

- "Where does the next grapheme cluster end?"
- "Is position `i` a word boundary?"
- "How many sentence boundaries exist in this text?"
- "Give me every boundary offset as a dense array."

The implementation follows Unicode Text Segmentation (`UAX #29`).

Three boundary types are supported:

- grapheme clusters
- words
- sentences

The public declarations live in [`include/segment.h`](../../../include/segment.h).
This directory is the internal engine behind those entry points.

## What A "Boundary" Means

The engine works on positions between code points.

Example text:

```text
A◌̈B
```

UTF-32 view:

```text
index:   0   1   2
cp:      A   ◌̈   B
gap:    ^0  ^1  ^2  ^3
```

For grapheme boundaries:

- `0` is always a boundary
- `1` is not a boundary because `A + ◌̈` is one grapheme cluster
- `2` is a boundary
- `3` is always a boundary

So the output boundary array is:

```text
[0, 2, 3]
```

The same idea applies to word and sentence segmentation.

## Pipeline Position

```text
UTF-32 text
   |
   v
+---------------------------+
| utils.h                   |
| property lookup + caches  |
+---------------------------+
   |
   +----> grapheme.c   (GB rules)
   +----> word.c       (WB rules)
   +----> sentence.c   (SB rules)
   |
   v
+---------------------------+
| iterators.c / segmenter.c |
| public wrappers           |
+---------------------------+
   |
   v
include/segment.h API
```

`utils.h` is the shared substrate. The rule files decide whether a candidate
position is a boundary. `iterators.c` and `segmenter.c` turn those predicates
into public APIs.

## File Layout

```text
src/algorithms/boundaries/
  grapheme.c   -- grapheme predicate + forward scanner
  word.c       -- word predicate + cached bulk path
  sentence.c   -- sentence predicate + abbreviation/span helpers
  iterators.c  -- public find/count/iterator entry points
  segmenter.c  -- bulk boundary arrays + aggregate stats
  utils.h      -- shared lookups, ASCII fast paths, caches, limits
  README.md    -- short maintenance-oriented overview
```

Why split it this way?

- `grapheme.c`, `word.c`, and `sentence.c` stay focused on Unicode rules
- `iterators.c` stays focused on API shape
- `segmenter.c` stays focused on output contracts
- `utils.h` prevents lookup / cache logic from being duplicated everywhere

## The Shared Layer: `utils.h`

Every rule file needs the same low-level building blocks:

- property lookup from generated LUT tables
- ASCII fast paths
- scratch-buffer-backed property caches
- bounded look-around limits for adversarial input

Core helpers:

- `get_grapheme_break_property()`
- `get_word_break_property()`
- `get_sentence_break_property()`
- `prepare_grapheme_break_property_cache()`
- `prepare_word_break_property_cache()`
- `prepare_sentence_break_property_cache()`

Important design choice:

- one-off checks do direct lookup
- bulk scans may precompute properties into the thread workspace scratch buffer

That is why many files expose two paths:

- direct predicate
- cached predicate

The cache is not heap-allocated per call. It reuses the thread-local workspace.

## 1. `grapheme.c`

### What It Does

`grapheme.c` decides grapheme cluster boundaries and provides the fast forward
scanner used by the bulk path.

Main entry points:

- `find_next_grapheme_boundary()`
- `find_next_grapheme_boundary_cached()`
- `decoder_is_grapheme_boundary()`
- `decoder_is_grapheme_boundary_cached()`

### How It Thinks

The core question is:

```text
Does the pair around position i stay inside the same cluster?
```

That logic lives in `grapheme_pair_is_cluster()`.

Most grapheme rules are pair-local:

- `CR x LF`
- Hangul `L / V / T / LV / LVT` combinations
- `Extend`, `ZWJ`, `SpacingMark`, `Prepend`

The expensive cases are isolated:

- `matches_indic_conjunct_rule()` for `GB9c`
- `matches_extended_pictographic_rule()` for emoji ZWJ sequences (`GB11`)
- `count_preceding_regional_indicators()` for flag pairing (`GB12/GB13`)

### Why It Has A Scanner

Repeatedly asking "is position `i` a grapheme boundary?" is fine for one-off
queries, but bulk collection wants a forward scanner:

```c
pos = find_next_grapheme_boundary(text, len, pos);
```

That avoids redundant work and is the reason grapheme bulk collection is
faster than a naive "test every position" loop.

### Fast Paths

- pure ASCII bulk scan
- ASCII pair-local fast path for one-step navigation
- optional cached property array for non-ASCII heavy text

## 2. `word.c`

### Why Word Breaking Is Harder

Word boundaries are not just "letter vs non-letter".

Rules need to see patterns such as:

- `letter x letter`
- `letter x mid-letter x letter`
- `numeric x numeric`
- Hebrew quotes
- Katakana runs
- `ExtendNumLet` bridges
- emoji / ZWJ exceptions
- Regional Indicator pairs

### Significant Characters

Many word rules ignore:

- `Extend`
- `Format`
- `ZWJ`

So `word.c` first defines walkers that skip those and find the previous / next
"significant" property.

Key helpers:

- `find_prev_word_significant()`
- `find_next_word_significant()`
- cached equivalents for precomputed properties

### Lazy Look-Around

Not every rule needs extra context.

So instead of eagerly computing:

- previous significant
- previous-previous significant
- next significant
- next-next significant

the code fetches `prev_prev` and `next_next` lazily only when a rule actually
needs them.

That keeps the common path cheaper.

### Cached Bulk Path

`decoder_is_word_boundary_cached()` is the main bulk predicate.

The collector and counter use it after `utils.h` has built a word-break
property array in the thread workspace.

## 3. `sentence.c`

### Why Sentence Breaking Is The Most Context-Heavy

Sentence segmentation has to distinguish real sentence ends from things like:

- abbreviations
- decimal or mixed punctuation contexts
- terminal punctuation followed by `Close` and `Space`
- `ATerm ... Lower` spans

Example intuition:

```text
Dr. Smith arrived.
```

The boundary after `Dr.` is not always a sentence break.

### Significant-Character Walkers

Like `word.c`, this file defines helpers that skip ignorable properties first:

- `find_prev_sentence_significant()`
- `find_next_sentence_significant()`

They skip `Extend` and `Format`, because those should not dominate the rule
decision.

### Focused Span Matchers

Instead of putting every sentence rule into one giant `if` ladder, the file
uses small helpers for specific spans:

- terminal punctuation followed by `Close`
- terminal punctuation followed by `Close + Space`
- `ATerm` before numeric or uppercase
- `ATerm ... Lower` span matching

This makes the abbreviation logic readable and keeps the main predicate from
becoming unmaintainable.

### Bounded Look-Around

Sentence rules can become dangerous on hostile input with huge runs of
whitespace / extender characters.

That is why the look-around loops are capped using:

- `DECODER_BOUNDARY_IGNORABLE_SCAN_LIMIT`
- `DECODER_BOUNDARY_CONTEXT_SCAN_LIMIT`

The goal is:

- correct behavior on normal text
- no accidental quadratic burn on adversarial text

## 4. `iterators.c`

`iterators.c` is the API-shaped layer.

It provides three families of entry points:

- `decoder_find_*_boundaries()`
- `decoder_count_*()`
- `decoder_*_iter_*()`

### `decoder_find_*_boundaries()`

These are thin wrappers. They do not reimplement the rules; they delegate to
`segmenter.c`.

### `decoder_count_*()`

These are optimized counting helpers:

- grapheme counting uses the forward scanner
- word / sentence counting loop over candidate positions and call the matching
  predicate, optionally through the cached path

### Iterators

The iterator structs are caller-owned and stack-friendly.

Pattern:

```c
decoder_grapheme_iter_t it;
decoder_segment_t seg;

decoder_grapheme_iter_init(&it, text, len);
while (decoder_grapheme_iter_next(&it, &seg)) {
    /* seg.start .. seg.end */
}
```

Design note:

- grapheme iteration reuses the dedicated next-boundary scanner
- word / sentence iterators intentionally stay simple and scan forward with the
  stateless predicate

That keeps the public convenience API straightforward even if it is not the
most specialized hot path.

## 5. `segmenter.c`

`segmenter.c` is the "collect everything" engine.

Its job is to turn boundary predicates into boundary arrays:

```text
[0, ..., len]
```

Important output contract:

- output starts with `0`
- output ends with `len` when capacity is sufficient
- if capacity is too small, the caller still gets the valid prefix that fit

That contract is centralized through `decoder_push_boundary()`.

### Three Collectors

- `segment_grapheme_boundaries()`
- `segment_word_boundaries()`
- `segment_sentence_boundaries()`

Each chooses the best available path for its boundary type:

- ASCII fast path
- cached property path
- direct scalar predicate path

### Statistics

The same file also computes aggregate boundary stats:

- grapheme count
- word count
- sentence count
- whitespace count
- punctuation count

## Performance Notes

This directory is not just a straightforward implementation of the Unicode
spec. It also contains deliberate performance structure.

### 1. ASCII Fast Paths

ASCII-heavy text is common. The engine has explicit fast paths for that case
instead of hoping the compiler will infer everything automatically.

### 2. Property Caches

Bulk scans often ask the same property question many times.

So for longer / non-ASCII-heavy text, the engine may build a property cache in
the thread workspace scratch buffer and reuse it during the scan.

### 3. Forward Scanners

For graphemes, the engine prefers "jump to next boundary" over "ask every
position". That is a major reason the bulk path is faster.

### 4. Bounded Look-Around

Unicode rules sometimes need context. But unlimited look-behind / look-ahead
is a denial-of-service footgun. This directory consistently caps those walks.

## Behavioral Notes

### 1. Word Count Is Unicode Boundary Count

`decoder_count_words()` follows UAX #29 boundaries.
That means it is a segmentation primitive, not a natural-language tokenizer.

If you only want lexical words, you may still need a post-filter over the
segments it returns.

### 2. Everything Is UTF-32 Here

These files operate on code point arrays, not UTF-8 byte offsets.

That keeps the Unicode rule logic simpler:

- each array element is one scalar value
- boundary positions are code point indices
- no per-rule UTF-8 decoding is needed

### 3. Bulk Output Uses Boundary Offsets

The engine does not allocate segment objects for bulk collection.
It returns boundary offsets, because they are compact and easy to consume:

```text
segments = [b0..b1), [b1..b2), [b2..b3), ...
```

## Minimal Mental Model

If you only want the short version, think of the directory like this:

```text
utils.h
  gives each code point a break property

grapheme.c / word.c / sentence.c
  answer: "is there a break here?"

iterators.c
  exposes the public count/find/iterator APIs

segmenter.c
  materializes full boundary arrays and stats
```

That is the whole architecture.
