# Boundary Algorithms

This directory contains Decoder's internal Unicode Text Segmentation
implementation for UAX #29 boundary detection on UTF-32 code point arrays.
The public API is declared in [`include/segment.h`](../../../include/segment.h).

## Scope

- Grapheme cluster boundaries
- Word boundaries
- Sentence boundaries
- Boundary collection helpers
- Boundary statistics used by the public API

## File Map

- `grapheme.c`
  Implements the grapheme-boundary predicate and the forward scanner used by
  the grapheme iterator.
- `word.c`
  Implements the word-boundary predicate, including the cached-property path
  used by bulk scans.
- `sentence.c`
  Implements the sentence-boundary predicate and the cached-property path used
  by bulk scans.
- `iterators.c`
  Provides the public `decoder_find_*_boundaries`, `decoder_count_*`, and
  iterator entry points.
- `segmenter.c`
  Collects full boundary arrays and computes aggregate segmentation stats.
- `utils.h`
  Shared internal helpers, property lookup routines, ASCII fast paths, and
  scratch-buffer helpers.
- `WALKTHROUGH.md`
  Developer-oriented explanation of how the boundary engine is structured and
  how the UAX #29 rule files fit together.

## Walkthrough

For a narrative, file-by-file explanation of the implementation, start with
[`WALKTHROUGH.md`](./WALKTHROUGH.md).

## Design Notes

- ASCII fast paths are kept local and explicit so the common case stays cheap.
- Word-boundary bulk scans reuse the thread workspace scratch buffer instead of
  allocating temporary property arrays.
- Regional-indicator backtracking is capped at 64 code points to avoid
  pathological scans on adversarial input.
- Boundary output arrays always start with `0` and end with `len` when the
  caller provides enough capacity.
- If an output buffer is too small, the implementation writes as much of the
  prefix as possible, reports how many entries were stored, and returns
  `DECODER_ERROR_BUFFER_TOO_SMALL`.

## Maintenance Checklist

- Keep this directory aligned with [`include/segment.h`](../../../include/segment.h)
  and [`src/internal/boundaries.h`](../../../src/internal/boundaries.h).
- If the generated Unicode tables change, re-run the UAX #29 conformance tests.
- Document any deliberate Unicode data workarounds close to the relevant helper
  in `utils.h`.

## Relevant Commands

```bash
make test-conformance-grapheme
make test-conformance-word
make test-conformance-sentence
make test-public-api
```

## Current Verification Status

- `test-public-api`: passing
- `test-conformance-grapheme`: passing
- `test-conformance-word`: passing
- `test-conformance-sentence`: passing
