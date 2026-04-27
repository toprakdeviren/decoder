# Scripts

Internal implementation of Decoder's UAX #24 script property API from
[`include/script.h`](../../../include/script.h). The module covers per-codepoint
script lookup, ScriptExtensions resolution, run segmentation, multi-script
analysis, regional taxonomy metadata, and the runtime script unification
engine.

## File map

- `metadata.c`: script names, descriptions, regional family taxonomy, and
  validity predicates. Also produces the rich `script_info_t` struct used by
  reporting tools.
- `classification.c`: per-script boolean predicates (Latin, Cyrillic, Greek,
  Arabic, …) — thin wrappers over `get_script()`.
- `bulk.c`: vectorisable script lookup and mixed-script detection over arrays.
- `extensions.c`: ScriptExtensions.txt lookup; returns the multi-script list
  for code points that participate in more than one script.
- `runs.c`: UAX #24 script-run segmentation including Common/Inherited
  resolution.
- `analysis.c`: string-level helpers (`is_script_mixed`, `get_primary_script`,
  `count_scripts`) layered on top of run detection.
- `unification.c`: mutable in-memory range manager with priority-based
  conflict resolution. Distinct from the static UCD lookup; used for tooling
  that combines UCD data with custom or legacy mappings.
- `scripts_internal.h`: shared helpers — inline `scripts_lookup_codepoint`
  and `scripts_get_fast` two-stage range search, plus character-database
  imports.
- `WALKTHROUGH.md`: developer-oriented explanation of how the lookup,
  extensions, run segmentation, and unification pieces fit together.

## Walkthrough

For a narrative explanation of the implementation, start with
[`WALKTHROUGH.md`](./WALKTHROUGH.md).

## Public contract notes

- `decoder_get_script()` is the canonical static lookup; it returns
  `DECODER_SCRIPT_UNKNOWN` for unassigned code points and never allocates.
- `decoder_get_script_extensions()` returns a heap array; callers must
  release it with `decoder_script_extensions_free()` (or its analogue).
- `decoder_detect_script_runs()` honours UAX #24 rules: Common and
  Inherited absorb into the surrounding run, combining marks inherit
  the script of their base.
- `decoder_get_script_family*()` taxonomy is informal — Unicode does not
  define "script families." Sea-borderline scripts (e.g. Coptic, Mongolian)
  follow the rationale in [`include/types.h`](../../../include/types.h)'s
  enum doc-comment.
- The unification engine (`decoder_script_unification_*`) is a runtime tool;
  it does not consult the UCD-backed LUTs and is unrelated to
  `decoder_get_script()`.

## Maintenance notes

- Keep this directory aligned with [`include/script.h`](../../../include/script.h)
  and [`src/internal/scripts.h`](../../../src/internal/scripts.h).
- The `get_script_family()` switch in `metadata.c` is exhaustive and relies on
  `-Wswitch` to flag missing enum values when new scripts are added to
  `decoder_script_t`.
- LUT regeneration (`scripts/generate_scripts_lut.py`) sources both
  `Scripts.txt` and `ScriptExtensions.txt`. Run conformance after touching
  either input.

## Validation

```bash
make test-public-api
make test-african-scripts
make test-script-unification
```
