# Algorithms Foundation Notes

This directory contains the low-level Unicode algorithms that back the public API.

Core translation units cleaned for open-source maintenance:

- `character_database.c`: UAX #44 logic layer over generated character-property LUTs.
- `emoji.c`: UTS #51 emoji properties and sequence parsing helpers.
- `scripts.c`: UAX #24 script lookup, script extensions, and script-run detection.
- `security.c`: UTS #39 confusable lookup, skeleton generation, and mixed-script checks.
- `utf_encoding.c`: UTF-8 / UTF-16 / UTF-32 validation and conversion helpers.

Maintenance notes:

- Generated Unicode data lives under `generated/lut/`; these files should stay logic-only.
- Internal `get_general_category()` returns the generated `CATEGORY_*` enum, not the public
  `decoder_category_t`.
- Public block IDs reserve `0` for `DECODER_BLOCK_NO_BLOCK`; internal block lookup is therefore
  1-based.

Recommended verification after edits in this area:

```bash
make test-public-api
make test_simd_optimizations
```

Performance measurements for the boundary engine live in
[`docs/performance.md`](../../docs/performance.md). Re-run them with:

```bash
make benchmark-boundaries
```
