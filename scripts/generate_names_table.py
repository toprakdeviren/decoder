#!/usr/bin/env python3
"""
Generate Unicode character name tables.

Sources:
  data/ucd/UnicodeData.txt   - explicit names + algorithmic range markers
  data/ucd/NameAliases.txt   - alternate names (control aliases, abbreviations,
                                corrections, alternates, figments)

Output:
  generated/lut/lut_uax44_names.h
  generated/lut/lut_uax44_names.c

Coverage:
  - Explicit names from UnicodeData.txt (e.g. "LATIN CAPITAL LETTER A")
  - Algorithmic ranges:
      * CJK Unified Ideographs (4E00..9FFF) and Extensions A..J
        -> "CJK UNIFIED IDEOGRAPH-{HEX}"
      * Tangut Ideograph (17000..187F7) and Supplement (18D00..18D08)
        -> "TANGUT IDEOGRAPH-{HEX}"
      * Hangul Syllables (AC00..D7A3) -> "HANGUL SYLLABLE {LVT}" computed
        in C using jamo short tables.
  - NameAliases.txt entries are added to the reverse-lookup table so
    decoder_from_name("LF") finds U+000A. They do NOT override the
    canonical name returned by decoder_get_name.

Layout:
  - name_pool[]: concatenated NUL-terminated names. Bytes-only, no padding.
  - unicode_names[]: sorted by cp.  {cp, name_offset}
  - unicode_name_alg_ranges[]: {start, end, alg_id} using simd_range_t.
  - unicode_names_by_name[]: sorted by upper-cased name. {name_offset, cp}.
"""

import re
from pathlib import Path

# Algorithmic name kinds. Must match the C enum order.
ALG_NONE = 0
ALG_CJK_UNIFIED = 1
ALG_TANGUT = 2
ALG_HANGUL = 3

ALG_PREFIXES = {
    ALG_CJK_UNIFIED: "CJK UNIFIED IDEOGRAPH-",
    ALG_TANGUT: "TANGUT IDEOGRAPH-",
    ALG_HANGUL: None,  # computed in C
}


def classify_range(inner):
    """Return ALG_* for a UnicodeData.txt range marker inner name (between <>)."""
    inner = inner.strip()
    if "CJK Ideograph" in inner:
        return ALG_CJK_UNIFIED
    if "Tangut Ideograph" in inner:
        return ALG_TANGUT
    if "Hangul Syllable" in inner:
        return ALG_HANGUL
    return ALG_NONE  # surrogates, private use


def parse_unicode_data(path):
    """Returns (explicit_names, alg_ranges).

    explicit_names: list of (cp:int, name:str) for fields where name does not
                    start with '<'.
    alg_ranges:     list of (start:int, end:int, alg_id:int).
    """
    explicit = []
    ranges = []
    pending_first = None  # (cp, alg_id) waiting for matching ", Last>"

    with open(path, 'r', encoding='utf-8') as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            fields = line.split(';')
            if len(fields) < 2:
                continue
            cp = int(fields[0], 16)
            name = fields[1]

            if name.startswith('<') and name.endswith('>'):
                inner = name[1:-1]
                if inner.endswith(', First'):
                    alg = classify_range(inner[:-len(', First')])
                    pending_first = (cp, alg)
                    continue
                if inner.endswith(', Last'):
                    if pending_first is None:
                        raise ValueError(f"', Last>' marker without matching First at U+{cp:04X}")
                    start, alg = pending_first
                    pending_first = None
                    if alg != ALG_NONE:
                        ranges.append((start, cp, alg))
                    continue
                # Other angle-bracket entries (<control>) — skip; aliases
                # supply names for these.
                continue

            explicit.append((cp, name))

    if pending_first is not None:
        raise ValueError(f"unmatched ', First>' at U+{pending_first[0]:04X}")

    explicit.sort(key=lambda e: e[0])
    ranges.sort(key=lambda r: r[0])
    return explicit, ranges


def parse_name_aliases(path):
    """Returns list of (cp:int, alias:str) for all alias kinds."""
    aliases = []
    with open(path, 'r', encoding='utf-8') as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            fields = line.split(';')
            if len(fields) < 2:
                continue
            cp = int(fields[0], 16)
            alias = fields[1].strip()
            aliases.append((cp, alias))
    return aliases


def build_pool(strings):
    """Build a string pool with deduplication.

    Returns (pool_bytes, offsets) where offsets[s] gives the byte offset of
    NUL-terminated `s` in the pool.
    """
    offsets = {}
    pool = bytearray()
    for s in strings:
        if s in offsets:
            continue
        offsets[s] = len(pool)
        pool.extend(s.encode('ascii'))
        pool.append(0)
    return bytes(pool), offsets


def emit_pool_literal(pool):
    """Emit pool as a C array initializer using printable chars and \\xHH escapes."""
    parts = []
    line = '    "'
    line_count = 0
    for b in pool:
        if b == 0:
            chunk = '\\0'
        elif b == ord('"'):
            chunk = '\\"'
        elif b == ord('\\'):
            chunk = '\\\\'
        elif 0x20 <= b < 0x7F:
            chunk = chr(b)
        else:
            chunk = f'\\x{b:02x}'
        if line_count >= 80:
            parts.append(line + '"')
            line = '    "'
            line_count = 0
        line += chunk
        line_count += len(chunk)
    if line != '    "':
        parts.append(line + '"')
    return '\n'.join(parts)


def emit_range(start, end, value):
    width = 5 if start > 0xFFFF or end > 0xFFFF else 4
    return f"    {{0x{start:0{width}X}, 0x{end:0{width}X}, {value}}},"


def main():
    root = Path(__file__).resolve().parent.parent
    ucd_dir = root / 'data' / 'ucd'
    out_c = root / 'generated' / 'lut' / 'lut_uax44_names.c'
    out_h = root / 'generated' / 'lut' / 'lut_uax44_names.h'

    explicit, ranges = parse_unicode_data(ucd_dir / 'UnicodeData.txt')
    aliases = parse_name_aliases(ucd_dir / 'NameAliases.txt')

    # Pool all unique name strings (explicit + aliases).
    all_strings = [name for _, name in explicit] + [a for _, a in aliases]
    pool, offsets = build_pool(all_strings)

    # Reverse-lookup table: every (cp, name) including aliases. Sorted by name.
    by_name = []
    seen_pairs = set()
    for cp, name in explicit:
        key = (name.upper(), cp)
        if key in seen_pairs:
            continue
        seen_pairs.add(key)
        by_name.append((name, cp))
    for cp, alias in aliases:
        key = (alias.upper(), cp)
        if key in seen_pairs:
            continue
        seen_pairs.add(key)
        by_name.append((alias, cp))
    by_name.sort(key=lambda p: p[0].upper())

    # Header
    h = []
    h.append("// AUTO-GENERATED FILE — DO NOT EDIT MANUALLY")
    h.append("// Generator: scripts/generate_names_table.py")
    h.append("// Source:    data/ucd/UnicodeData.txt + NameAliases.txt")
    h.append("")
    h.append("#ifndef LUT_UAX44_NAMES_H")
    h.append("#define LUT_UAX44_NAMES_H")
    h.append("")
    h.append("#include <stddef.h>")
    h.append("#include <stdint.h>")
    h.append('#include "simd.h"')
    h.append("")
    h.append("#ifdef __cplusplus")
    h.append('extern "C" {')
    h.append("#endif")
    h.append("")
    h.append("// Algorithmic-name kinds. simd_range_t.value is one of these.")
    h.append("typedef enum {")
    h.append(f"    NAME_ALG_NONE          = {ALG_NONE},")
    h.append(f"    NAME_ALG_CJK_UNIFIED   = {ALG_CJK_UNIFIED},  // \"CJK UNIFIED IDEOGRAPH-{{HEX}}\"")
    h.append(f"    NAME_ALG_TANGUT        = {ALG_TANGUT},  // \"TANGUT IDEOGRAPH-{{HEX}}\"")
    h.append(f"    NAME_ALG_HANGUL        = {ALG_HANGUL},  // computed from L/V/T jamo")
    h.append("} unicode_name_alg_t;")
    h.append("")
    h.append("// String pool: concatenated NUL-terminated names.")
    h.append("extern const char unicode_name_pool[];")
    h.append("extern const size_t unicode_name_pool_size;")
    h.append("")
    h.append("// Forward (cp -> name) lookup.")
    h.append("typedef struct {")
    h.append("    uint32_t cp;")
    h.append("    uint32_t name_offset;  // byte offset into unicode_name_pool")
    h.append("} unicode_name_entry_t;")
    h.append("")
    h.append("extern const unicode_name_entry_t unicode_names[];  // sorted by cp")
    h.append("extern const size_t unicode_names_count;")
    h.append("")
    h.append("// Algorithmic-name ranges (simd_range_t.value = unicode_name_alg_t).")
    h.append("extern const simd_range_t unicode_name_alg_ranges[];")
    h.append("extern const size_t unicode_name_alg_ranges_count;")
    h.append("")
    h.append("// Reverse (name -> cp) lookup; includes aliases. Sorted by upper-cased name.")
    h.append("typedef struct {")
    h.append("    uint32_t name_offset;")
    h.append("    uint32_t cp;")
    h.append("} unicode_name_lookup_t;")
    h.append("")
    h.append("extern const unicode_name_lookup_t unicode_names_by_name[];")
    h.append("extern const size_t unicode_names_by_name_count;")
    h.append("")
    h.append("#ifdef __cplusplus")
    h.append("}")
    h.append("#endif")
    h.append("")
    h.append("#endif /* LUT_UAX44_NAMES_H */")
    h.append("")
    out_h.write_text('\n'.join(h), encoding='utf-8')

    # Source
    c = []
    c.append("// AUTO-GENERATED FILE — DO NOT EDIT MANUALLY")
    c.append("// Generator: scripts/generate_names_table.py")
    c.append("// Source:    data/ucd/UnicodeData.txt + NameAliases.txt")
    c.append("")
    c.append('#include "lut_uax44_names.h"')
    c.append("")
    c.append("const char unicode_name_pool[] =")
    c.append(emit_pool_literal(pool))
    c.append("    ;")
    c.append("")
    c.append("const size_t unicode_name_pool_size = sizeof(unicode_name_pool);")
    c.append("")
    c.append("const unicode_name_entry_t unicode_names[] = {")
    for cp, name in explicit:
        c.append(f"    {{0x{cp:05X}, {offsets[name]}}},")
    c.append("};")
    c.append("")
    c.append("const size_t unicode_names_count =")
    c.append("    sizeof(unicode_names) / sizeof(unicode_names[0]);")
    c.append("")
    c.append("const simd_range_t unicode_name_alg_ranges[] = {")
    for start, end, alg in ranges:
        c.append(emit_range(start, end, alg))
    c.append("};")
    c.append("")
    c.append("const size_t unicode_name_alg_ranges_count =")
    c.append("    sizeof(unicode_name_alg_ranges) / sizeof(unicode_name_alg_ranges[0]);")
    c.append("")
    c.append("const unicode_name_lookup_t unicode_names_by_name[] = {")
    for name, cp in by_name:
        c.append(f"    {{{offsets[name]}, 0x{cp:05X}}},")
    c.append("};")
    c.append("")
    c.append("const size_t unicode_names_by_name_count =")
    c.append("    sizeof(unicode_names_by_name) / sizeof(unicode_names_by_name[0]);")
    c.append("")
    out_c.write_text('\n'.join(c), encoding='utf-8')

    print(f"Generated {out_h}")
    print(f"Generated {out_c}")
    print(f"  Explicit names:        {len(explicit):,}")
    print(f"  Algorithmic ranges:    {len(ranges)}")
    print(f"  Aliases:               {len(aliases):,}")
    print(f"  Pool size:             {len(pool):,} bytes")
    print(f"  Reverse-lookup rows:   {len(by_name):,}")


if __name__ == '__main__':
    main()
