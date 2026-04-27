# API Layer

`src/api` contains the thin public wrappers that adapt the lower-level
algorithm/core modules to the exported `decoder_*` API surface.

## File Map

- `normalization.c`: public normalization wrappers, including UTF-8-native
  convenience entrypoints.
- `security.c`: public security, identifier, spoofing, and script-analysis
  wrappers.

## Maintenance Notes

- Keep this layer small. Public argument validation and status-code translation
  belong here; Unicode algorithm policy belongs in `src/algorithms` and
  execution strategy belongs in `src/core` / `src/platform`.
- File names intentionally avoid redundant `api_` prefixes because the
  directory already expresses that role.
- Wrapper contracts should never silently hide allocation failures or output
  truncation. If a lower layer can report `OUT_OF_MEMORY` or
  `BUFFER_TOO_SMALL`, surface that status explicitly.

## Verification

```bash
make inspect-fixlist DIR=src/api SEVERITIES=error,warning
make test-public-api
```
