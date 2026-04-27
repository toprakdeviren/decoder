# Casemapping

Internal implementation of the public APIs in `include/case.h`. The module covers simple code point transforms, full string mappings, locale-aware overrides, case folding, UTF-8 helpers, and case-property predicates.

## File map

- `core.c`: LUT lookups, ASCII fast-path detection, and lightweight character classification helpers.
- `chars.c`: single-codepoint transforms and full mapping extraction helpers.
- `strings.c`: UTF-32 string transforms, titlecasing, and locale-aware string assembly.
- `context.c`: context-sensitive lowercasing helpers such as Greek final sigma and Turkic dotted/dotless I overrides.
- `folding.c`: full case folding and case-insensitive comparison.
- `utf8.c`: legacy UTF-8 helpers kept internal; public UTF-8 APIs are wired through `src/core/case.c`.
- `converter.c`: small internal converter object helpers.
- `properties.c`: derived `changes_when_*` predicates and optional statistics helpers.
- `utils.h`: shared internal declarations.
- `WALKTHROUGH.md`: developer-oriented explanation of how LUT lookup, context
  rules, string assembly, and folding fit together.

## Walkthrough

For a narrative explanation of the implementation, start with
[`WALKTHROUGH.md`](./WALKTHROUGH.md).

## Supported tailoring

- Default string lower/title paths apply Unicode final sigma handling for `U+03A3`.
- Locale-aware upper/lower/fold paths implement Turkish and Azerbaijani dotted/dotless I rules.
- Other locale tags currently fall back to the default Unicode mappings. The enum values remain in place, but dedicated tailorings for Lithuanian, Dutch, Polish, Armenian, and Georgian are not implemented here yet.

## Public contract notes

- String APIs use full mappings, so expansions like `ß -> SS` are preserved even on locale-sensitive paths.
- Single-codepoint APIs return only the first code point of a multi-codepoint mapping; use the `_full` variants when expansion matters.
- `_full` helpers return `0` when the caller-provided buffer is too small.
- Public UTF-8 APIs currently expose upper, lower, and case-fold operations. Titlecasing is available only through the UTF-32 APIs.

## Validation

Validated with:

- `make test-public-api`
- `make test-case-folding-properties`
- `make test-case-folding-extended`
