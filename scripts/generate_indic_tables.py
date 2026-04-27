#!/usr/bin/env python3
"""
Generate Indic_Syllabic_Category and Indic_Positional_Category range tables.

Sources:
  data/ucd/IndicSyllabicCategory.txt
  data/ucd/IndicPositionalCategory.txt

Output:
  generated/lut/lut_uax44_indic.h
  generated/lut/lut_uax44_indic.c

Both properties are stored as `simd_range_t` arrays where the value field
is the matching `decoder_indic_*_category_t` enum value. Code points
outside any range fall back to OTHER (syllabic) or NA (positional).

The mapping from UCD value strings to enum values must stay in sync with
`include/types.h`. The script asserts on unknown values to catch drift
when a new Unicode version introduces a new category.
"""

import re
from pathlib import Path

SYLLABIC_VALUE_TO_ENUM = {
    "Other":                          0,
    "Avagraha":                       1,
    "Bindu":                          2,
    "Brahmi_Joining_Number":          3,
    "Cantillation_Mark":              4,
    "Consonant":                      5,
    "Consonant_Dead":                 6,
    "Consonant_Final":                7,
    "Consonant_Head_Letter":          8,
    "Consonant_Initial_Postfixed":    9,
    "Consonant_Killer":              10,
    "Consonant_Medial":              11,
    "Consonant_Placeholder":         12,
    "Consonant_Preceding_Repha":     13,
    "Consonant_Prefixed":            14,
    "Consonant_Subjoined":           15,
    "Consonant_Succeeding_Repha":    16,
    "Consonant_With_Stacker":        17,
    "Gemination_Mark":               18,
    "Invisible_Stacker":             19,
    "Joiner":                        20,
    "Modifying_Letter":              21,
    "Non_Joiner":                    22,
    "Nukta":                         23,
    "Number":                        24,
    "Number_Joiner":                 25,
    "Pure_Killer":                   26,
    "Register_Shifter":              27,
    "Reordering_Killer":             28,
    "Syllable_Modifier":             29,
    "Tone_Letter":                   30,
    "Tone_Mark":                     31,
    "Virama":                        32,
    "Visarga":                       33,
    "Vowel":                         34,
    "Vowel_Dependent":               35,
    "Vowel_Independent":             36,
}

POSITIONAL_VALUE_TO_ENUM = {
    "NA":                              0,
    "Right":                           1,
    "Left":                            2,
    "Visual_Order_Left":               3,
    "Left_And_Right":                  4,
    "Top":                             5,
    "Bottom":                          6,
    "Top_And_Bottom":                  7,
    "Top_And_Right":                   8,
    "Top_And_Left":                    9,
    "Top_And_Left_And_Right":         10,
    "Bottom_And_Right":               11,
    "Bottom_And_Left":                12,
    "Top_And_Bottom_And_Right":       13,
    "Top_And_Bottom_And_Left":        14,
    "Overstruck":                     15,
}


def parse_property(path, value_to_enum):
    """Returns sorted list of (start, end, enum_value)."""
    entries = []
    pattern = re.compile(r'([0-9A-Fa-f]+)(?:\.\.([0-9A-Fa-f]+))?\s*;\s*([A-Za-z_]+)')
    with open(path, 'r', encoding='utf-8') as f:
        for line in f:
            stripped = line.strip()
            if not stripped or stripped.startswith('#'):
                continue
            m = pattern.match(stripped)
            if not m:
                continue
            start = int(m.group(1), 16)
            end = int(m.group(2), 16) if m.group(2) else start
            value = m.group(3)
            if value not in value_to_enum:
                raise ValueError(f"Unknown value '{value}' in {path}; "
                                 f"add it to the enum table.")
            entries.append((start, end, value_to_enum[value]))
    entries.sort(key=lambda e: e[0])
    return entries


def merge_adjacent(entries):
    """Coalesce adjacent ranges with the same value to keep the table compact."""
    if not entries:
        return entries
    merged = [entries[0]]
    for start, end, value in entries[1:]:
        ps, pe, pv = merged[-1]
        if value == pv and start == pe + 1:
            merged[-1] = (ps, end, pv)
        else:
            merged.append((start, end, value))
    return merged


def emit_range(start, end, value):
    width = 5 if start > 0xFFFF or end > 0xFFFF else 4
    return f"    {{0x{start:0{width}X}, 0x{end:0{width}X}, {value}}},"


def main():
    root = Path(__file__).resolve().parent.parent
    ucd = root / 'data' / 'ucd'
    out_h = root / 'generated' / 'lut' / 'lut_uax44_indic.h'
    out_c = root / 'generated' / 'lut' / 'lut_uax44_indic.c'

    syllabic = merge_adjacent(parse_property(ucd / 'IndicSyllabicCategory.txt',
                                              SYLLABIC_VALUE_TO_ENUM))
    positional = merge_adjacent(parse_property(ucd / 'IndicPositionalCategory.txt',
                                                POSITIONAL_VALUE_TO_ENUM))

    h = []
    h.append("// AUTO-GENERATED FILE — DO NOT EDIT MANUALLY")
    h.append("// Generator: scripts/generate_indic_tables.py")
    h.append("// Sources:   data/ucd/IndicSyllabicCategory.txt")
    h.append("//            data/ucd/IndicPositionalCategory.txt")
    h.append("")
    h.append("#ifndef LUT_UAX44_INDIC_H")
    h.append("#define LUT_UAX44_INDIC_H")
    h.append("")
    h.append("#include <stddef.h>")
    h.append("#include <stdint.h>")
    h.append('#include "simd.h"')
    h.append("")
    h.append("#ifdef __cplusplus")
    h.append('extern "C" {')
    h.append("#endif")
    h.append("")
    h.append("// simd_range_t.value is a decoder_indic_syllabic_category_t enum value.")
    h.append("extern const simd_range_t indic_syllabic_ranges[];")
    h.append("extern const size_t indic_syllabic_ranges_count;")
    h.append("")
    h.append("// simd_range_t.value is a decoder_indic_positional_category_t enum value.")
    h.append("extern const simd_range_t indic_positional_ranges[];")
    h.append("extern const size_t indic_positional_ranges_count;")
    h.append("")
    h.append("#ifdef __cplusplus")
    h.append("}")
    h.append("#endif")
    h.append("")
    h.append("#endif /* LUT_UAX44_INDIC_H */")
    h.append("")
    out_h.write_text('\n'.join(h), encoding='utf-8')

    c = []
    c.append("// AUTO-GENERATED FILE — DO NOT EDIT MANUALLY")
    c.append("// Generator: scripts/generate_indic_tables.py")
    c.append("")
    c.append('#include "lut_uax44_indic.h"')
    c.append("")
    c.append("const simd_range_t indic_syllabic_ranges[] = {")
    for start, end, value in syllabic:
        c.append(emit_range(start, end, value))
    c.append("};")
    c.append("")
    c.append("const size_t indic_syllabic_ranges_count =")
    c.append("    sizeof(indic_syllabic_ranges) / sizeof(indic_syllabic_ranges[0]);")
    c.append("")
    c.append("const simd_range_t indic_positional_ranges[] = {")
    for start, end, value in positional:
        c.append(emit_range(start, end, value))
    c.append("};")
    c.append("")
    c.append("const size_t indic_positional_ranges_count =")
    c.append("    sizeof(indic_positional_ranges) / sizeof(indic_positional_ranges[0]);")
    c.append("")
    out_c.write_text('\n'.join(c), encoding='utf-8')

    print(f"Generated {out_h}")
    print(f"Generated {out_c}")
    print(f"  Syllabic ranges:   {len(syllabic):,}")
    print(f"  Positional ranges: {len(positional):,}")


if __name__ == '__main__':
    main()
