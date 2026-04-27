#!/usr/bin/env python3
"""
Generate UAX #44 Age property tables from DerivedAge.txt.

Source:
  data/ucd/DerivedAge.txt

Output:
  generated/lut/lut_uax44_age.h
  generated/lut/lut_uax44_age.c

The Age property records the Unicode version in which a code point was
first assigned. Code points not listed in DerivedAge.txt are unassigned.

Encoding:
  - simd_range_t.value is an index into age_strings[]/age_packed[]
  - age_strings[i] -> "1.1", "17.0", ...
  - age_packed[i]  -> major * 256 + minor (uint16_t)
  - default value (UINT32_MAX) signals unassigned
"""

import re
from pathlib import Path


def parse_age(filepath):
    """Parse DerivedAge.txt -> list of (start, end, major, minor)."""
    entries = []
    pattern = re.compile(
        r'([0-9A-Fa-f]+)(?:\.\.([0-9A-Fa-f]+))?\s*;\s*(\d+)\.(\d+)'
    )
    with open(filepath, 'r', encoding='utf-8') as f:
        for line in f:
            stripped = line.strip()
            if not stripped or stripped.startswith('#'):
                continue
            m = pattern.match(stripped)
            if not m:
                continue
            start = int(m.group(1), 16)
            end = int(m.group(2), 16) if m.group(2) else start
            major = int(m.group(3))
            minor = int(m.group(4))
            entries.append((start, end, major, minor))
    entries.sort(key=lambda e: e[0])
    return entries


def collect_versions(entries):
    """Return list of unique (major, minor) sorted ascending."""
    seen = set()
    for _, _, major, minor in entries:
        seen.add((major, minor))
    return sorted(seen)


def format_range(start, end, value):
    width = 5 if start > 0xFFFF or end > 0xFFFF else 4
    return f"    {{0x{start:0{width}X}, 0x{end:0{width}X}, {value}}},"


def main():
    root = Path(__file__).resolve().parent.parent
    ucd = root / 'data' / 'ucd' / 'DerivedAge.txt'
    out_c = root / 'generated' / 'lut' / 'lut_uax44_age.c'
    out_h = root / 'generated' / 'lut' / 'lut_uax44_age.h'

    entries = parse_age(ucd)
    versions = collect_versions(entries)
    version_index = {v: i for i, v in enumerate(versions)}

    h = []
    h.append("// AUTO-GENERATED FILE — DO NOT EDIT MANUALLY")
    h.append("// Generator: scripts/generate_age_table.py")
    h.append("// Source:    data/ucd/DerivedAge.txt")
    h.append("")
    h.append("#ifndef LUT_UAX44_AGE_H")
    h.append("#define LUT_UAX44_AGE_H")
    h.append("")
    h.append("#include <stddef.h>")
    h.append("#include <stdint.h>")
    h.append('#include "simd.h"')
    h.append("")
    h.append("#ifdef __cplusplus")
    h.append('extern "C" {')
    h.append("#endif")
    h.append("")
    h.append("// simd_range_t.value is an index into age_strings[]/age_packed[].")
    h.append("// Code points outside any range are unassigned.")
    h.append("extern const simd_range_t age_ranges[];")
    h.append("extern const size_t age_ranges_count;")
    h.append("")
    h.append("// Parallel arrays indexed by simd_range_t.value:")
    h.append('//   age_strings[i] -> e.g. "1.1", "17.0"')
    h.append("//   age_packed[i]  -> (major << 8) | minor")
    h.append("extern const char *const age_strings[];")
    h.append("extern const uint16_t age_packed[];")
    h.append("extern const size_t age_versions_count;")
    h.append("")
    h.append("#ifdef __cplusplus")
    h.append("}")
    h.append("#endif")
    h.append("")
    h.append("#endif /* LUT_UAX44_AGE_H */")
    h.append("")
    out_h.write_text('\n'.join(h), encoding='utf-8')

    c = []
    c.append("// AUTO-GENERATED FILE — DO NOT EDIT MANUALLY")
    c.append("// Generator: scripts/generate_age_table.py")
    c.append("// Source:    data/ucd/DerivedAge.txt")
    c.append("")
    c.append('#include "lut_uax44_age.h"')
    c.append("")
    c.append("const simd_range_t age_ranges[] = {")
    for start, end, major, minor in entries:
        c.append(format_range(start, end, version_index[(major, minor)]))
    c.append("};")
    c.append("")
    c.append("const size_t age_ranges_count =")
    c.append("    sizeof(age_ranges) / sizeof(age_ranges[0]);")
    c.append("")
    c.append("const char *const age_strings[] = {")
    for major, minor in versions:
        c.append(f'    "{major}.{minor}",')
    c.append("};")
    c.append("")
    c.append("const uint16_t age_packed[] = {")
    for major, minor in versions:
        c.append(f"    (uint16_t)(({major} << 8) | {minor}),")
    c.append("};")
    c.append("")
    c.append("const size_t age_versions_count =")
    c.append("    sizeof(age_strings) / sizeof(age_strings[0]);")
    c.append("")
    out_c.write_text('\n'.join(c), encoding='utf-8')

    print(f"Generated {out_h}")
    print(f"Generated {out_c}")
    print(f"  Age ranges: {len(entries)}")
    print(f"  Unique versions: {len(versions)} ({versions[0][0]}.{versions[0][1]} .. {versions[-1][0]}.{versions[-1][1]})")


if __name__ == '__main__':
    main()
