# Core Layer

`src/core/` contains the thin public-facing wrapper layer that sits between:

- `include/*.h`: the stable public API surface
- `src/algorithms/`: Unicode rule implementations
- `src/internal/`: private helper contracts

File map:

- `init.c`: library lifecycle and thread-local error state
- `encoding.c`: UTF wrapper functions
- `case.c`: case-mapping wrappers and UTF-8 convenience paths
- `emoji.c`: emoji property/sequence wrappers
- `properties.c`: character property, script, and block wrappers
- `segmentation.c`: grapheme/word/sentence navigation wrappers
- `parallel.c`: parallel convenience APIs
- `types*/`: private enums/structs used across the engine

Maintenance notes:

- Keep this layer thin. Unicode logic belongs in `src/algorithms/`.
- Prefer returning public `DECODER_*` status codes here even when internal
  helpers use narrower enums or raw negative codes.
- `types_internal.h` is private; external consumers should not include it.

Recommended verification after edits:

```bash
make test-public-api
make test_simd_optimizations
```
