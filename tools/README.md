# Decoder Tools

This directory contains command-line tools built on top of the Decoder library.

## Build

```bash
make all-tools
```

Or build individual tools:

```bash
make pdf-normalize
make text-normalize
make pdf-ocr
```

Optional dependencies:

- MuPDF for `pdf_normalize`
- macOS + Apple Vision for `pdf_ocr`

The wrapper script [`decoder`](decoder) dispatches to the individual tools after build or install.

## Tool Summary

- `decoder`: unified CLI; dispatches `pdf` and `normalize` subcommands and runs an OCR fallback when MuPDF returns too little text
- `pdf_normalize`: PDF/EPUB text extraction, Decoder cleanup, `.txt` or `.md` output
- `text_normalize`: normalize UTF-8 text through Decoder
- `pdf_ocr`: OCR fallback for scanned PDFs (macOS only)

## pdf_normalize

`pdf_normalize` uses MuPDF to extract text and Decoder to validate, normalize, repair, unwrap, and emit cleaned output.

### Current defaults

- `--txt` is the default output format
- `--repair` is effectively on by default
- `--layout-aware` is on by default
- page markers are off by default
- single-file mode writes next to the input if `-o` is omitted

### Common usage

```bash
# Write book.txt next to book.pdf
./build/pdf_normalize book.pdf

# Write book.md next to book.pdf
./build/pdf_normalize book.pdf --md

# Disable text repairs
./build/pdf_normalize book.pdf --md --no-repair

# Preserve page markers explicitly
./build/pdf_normalize book.pdf --md --pagination

# Directory mode
./build/pdf_normalize ./library -o ./out -j 4
```

### CLI

```text
pdf_normalize <input.pdf|input_dir> [options]

  -o, --output <path>   Output file or directory
  -f, --form <form>     nfc, nfd, nfkc, nfkd
  --txt                 Save as .txt (default)
  --md                  Save as .md
  -s, --sanitize        Apply sanitization preset
  --repair              Enable default repairs
  --no-repair           Disable hyphen + glyph repair
  --repair-hyphens      Enable hyphen repair explicitly
  --repair-glyphs       Enable glyph repair explicitly
  --no-repair-hyphens   Disable hyphen repair
  --no-repair-glyphs    Disable glyph repair
  --unwrap              Join soft line breaks
  --layout-aware        Enable layout-aware extraction (default)
  --no-layout-aware     Disable layout-aware extraction
  --pagination          Preserve page boundaries in output
  --no-pagination       Do not emit page separators/headings (default)
  -p, --pages <range>   Page range
  -j, --jobs <N>        Parallel threads in directory mode
  -v, --verbose         Verbose stderr logging
  --stats               Print summary stats
```

### Notes

- Markdown mode includes heading/TOC/reflow heuristics on top of extracted text.
- When pagination is disabled, cross-page hyphen continuations such as `gönderil-` + `mişdir` are merged.
- Pagination mode is available when you need page boundaries preserved for review or auditing.

## text_normalize

`text_normalize` is the plain-text entry point when the input is already UTF-8 text and you only want Decoder normalization / sanitization.

Typical use:

```bash
./build/text_normalize raw.txt -o clean.txt
cat raw.txt | ./build/text_normalize > clean.txt
```

## pdf_ocr

`pdf_ocr` is the OCR fallback for scanned PDFs on macOS. It is slower than `pdf_normalize`, but useful when the PDF has no reliable text layer.

Typical use:

```bash
./build/pdf_ocr scanned.pdf -o scanned.txt
./build/pdf_ocr scanned.pdf --pages 1-5 -o sample.txt
```

## Benchmarks

Useful top-level targets:

```bash
make benchmark-pdf
make benchmark-boundaries
make bench-api
```

## License

Same as the main project. See [`LICENSE`](../LICENSE).
