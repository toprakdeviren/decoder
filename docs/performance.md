# Performance Notes

This document records the current segmentation throughput of Decoder's
`UAX #29` boundary engine.

Scope:

- The numbers below come from [`tests/bench_boundaries.c`](../tests/bench_boundaries.c).
- The benchmark exercises the UTF-32 core segmentation paths directly.
- UTF-8 decoding cost is not included.
- `count_*` and `find_*_boundaries` are both measured.

Reproduce:

```bash
make benchmark-boundaries
```

Benchmark environment:

- Host: `Mac16,1`
- CPU: `Apple M4`
- RAM: `32 GiB`
- OS: `Darwin 25.4.0 arm64`
- Build: `make benchmark-boundaries` using the release flags from [`Makefile`](../Makefile)

Unit notes:

- Throughput is reported as `Mcp/s` = million Unicode code points per second.
- For a rough UTF-32 input bandwidth conversion, `1 Mcp/s ~= 4 MB/s` of raw input scan rate.
- Real end-to-end UTF-8 workloads will be lower because decoding and caller-side work are excluded here.

## Latest Boundary Throughput

Count throughput (`decoder_count_graphemes`, `decoder_count_words`, `decoder_count_sentences`):

| Corpus | Grapheme | Word | Sentence |
| --- | ---: | ---: | ---: |
| ASCII | 2016.7 Mcp/s | 272.5 Mcp/s | 64.5 Mcp/s |
| Mixed non-ASCII | 64.7 Mcp/s | 131.4 Mcp/s | 85.2 Mcp/s |
| Emoji / ZWJ heavy | 93.5 Mcp/s | 93.9 Mcp/s | 29.3 Mcp/s |
| Combining-mark heavy | 194.4 Mcp/s | 240.0 Mcp/s | 30.2 Mcp/s |

Find throughput (`decoder_find_grapheme_boundaries`, `decoder_find_word_boundaries`,
`decoder_find_sentence_boundaries`):

| Corpus | Grapheme | Word | Sentence |
| --- | ---: | ---: | ---: |
| ASCII | 1883.5 Mcp/s | 263.8 Mcp/s | 63.2 Mcp/s |
| Mixed non-ASCII | 62.9 Mcp/s | 161.3 Mcp/s | 96.9 Mcp/s |
| Emoji / ZWJ heavy | 90.9 Mcp/s | 160.2 Mcp/s | 33.4 Mcp/s |
| Combining-mark heavy | 177.8 Mcp/s | 290.2 Mcp/s | 29.2 Mcp/s |

## Interpretation

- ASCII grapheme segmentation is the best-case fast path and currently reaches about `2.0 Gcp/s`.
- Word segmentation is consistently faster than sentence segmentation on non-ASCII text because sentence rules need deeper contextual lookaround.
- Emoji-heavy sentence segmentation is much slower in absolute throughput, but the cached bulk path still removes the worst scalar behavior.
- Combining-heavy grapheme segmentation is now near parity with the scalar baseline instead of the earlier regression.

## Maintenance

- Re-run the benchmark after changing files under [`src/algorithms/boundaries`](../src/algorithms/boundaries) or [`src/core/segmentation.c`](../src/core/segmentation.c).
- If benchmark output changes meaningfully, update the tables in this file together with the code change.
