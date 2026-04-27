#!/usr/bin/env python3
"""
Generate C lookup tables for Unicode text boundary properties.
Reads:
  - data/ucd/auxiliary/GraphemeBreakProperty.txt
  - data/ucd/auxiliary/WordBreakProperty.txt
  - data/ucd/auxiliary/SentenceBreakProperty.txt
  - data/ucd/LineBreak.txt
Generates:
  - generated/lut/lut_boundaries.c
"""

import os
import re
import sys
from pathlib import Path

# Enum mappings based on src/algorithms/boundaries.h and uax14_linebreak.h

GRAPHEME_MAP = {
    'CR': 'GRAPHEME_BREAK_CR',
    'LF': 'GRAPHEME_BREAK_LF',
    'Control': 'GRAPHEME_BREAK_CONTROL',
    'Extend': 'GRAPHEME_BREAK_EXTEND',
    'ZWJ': 'GRAPHEME_BREAK_ZWJ',
    'Regional_Indicator': 'GRAPHEME_BREAK_REGIONAL_INDICATOR',
    'Prepend': 'GRAPHEME_BREAK_PREPEND',
    'SpacingMark': 'GRAPHEME_BREAK_SPACING_MARK',
    'L': 'GRAPHEME_BREAK_L',
    'V': 'GRAPHEME_BREAK_V',
    'T': 'GRAPHEME_BREAK_T',
    'LV': 'GRAPHEME_BREAK_LV',
    'LVT': 'GRAPHEME_BREAK_LVT',
    'Extended_Pictographic': 'GRAPHEME_BREAK_EXTENDED_PICTOGRAPHIC',
    'Other': 'GRAPHEME_BREAK_OTHER'
}

WORD_MAP = {
    'CR': 'WB_PROP_CR',
    'LF': 'WB_PROP_LF',
    'Newline': 'WB_PROP_NEWLINE',
    'Extend': 'WB_PROP_EXTEND',
    'ZWJ': 'WB_PROP_ZWJ',
    'Regional_Indicator': 'WB_PROP_REGIONAL_INDICATOR',
    'Format': 'WB_PROP_FORMAT',
    'Katakana': 'WB_PROP_KATAKANA',
    'Hebrew_Letter': 'WB_PROP_HEBREW_LETTER',
    'ALetter': 'WB_PROP_ALETTER',
    'Single_Quote': 'WB_PROP_SINGLE_QUOTE',
    'Double_Quote': 'WB_PROP_DOUBLE_QUOTE',
    'MidNumLet': 'WB_PROP_MID_NUM_LET',
    'MidLetter': 'WB_PROP_MID_LETTER',
    'MidNum': 'WB_PROP_MID_NUM',
    'Numeric': 'WB_PROP_NUMERIC',
    'ExtendNumLet': 'WB_PROP_EXTEND_NUM_LET',
    'WSegSpace': 'WB_PROP_WSEG_SPACE',
    'Extended_Pictographic': 'WB_PROP_EXTENDED_PICTOGRAPHIC',
    'Other': 'WB_PROP_OTHER'
}

SENTENCE_MAP = {
    'CR': 'SENTENCE_BREAK_CR',
    'LF': 'SENTENCE_BREAK_LF',
    'Sep': 'SENTENCE_BREAK_SEP',
    'Extend': 'SENTENCE_BREAK_EXTEND',
    'Sp': 'SENTENCE_BREAK_SP',
    'Lower': 'SENTENCE_BREAK_LOWER',
    'Upper': 'SENTENCE_BREAK_UPPER',
    'OLetter': 'SENTENCE_BREAK_OLETTER',
    'Numeric': 'SENTENCE_BREAK_NUMERIC',
    'ATerm': 'SENTENCE_BREAK_ATERM',
    'SContinue': 'SENTENCE_BREAK_SCONTINUE',
    'STerm': 'SENTENCE_BREAK_STERM',
    'Close': 'SENTENCE_BREAK_CLOSE',
    'Format': 'SENTENCE_BREAK_FORMAT',
    'Other': 'SENTENCE_BREAK_OTHER'
}

LINE_MAP = {
    'XX': 'LB_XX', 'OP': 'LB_OP', 'CL': 'LB_CL', 'CP': 'LB_CP',
    'QU': 'LB_QU', 'GL': 'LB_GL', 'NS': 'LB_NS', 'EX': 'LB_EX',
    'SY': 'LB_SY', 'IS': 'LB_IS', 'PR': 'LB_PR', 'PO': 'LB_PO',
    'NU': 'LB_NU', 'AL': 'LB_AL', 'HL': 'LB_HL', 'ID': 'LB_ID',
    'IN': 'LB_IN', 'HY': 'LB_HY', 'BA': 'LB_BA', 'BB': 'LB_BB',
    'B2': 'LB_B2', 'ZW': 'LB_ZW', 'CM': 'LB_CM', 'WJ': 'LB_WJ',
    'H2': 'LB_H2', 'H3': 'LB_H3', 'JL': 'LB_JL', 'JV': 'LB_JV',
    'JT': 'LB_JT', 'RI': 'LB_RI', 'EB': 'LB_EB', 'EM': 'LB_EM',
    'ZWJ': 'LB_ZWJ', 'CB': 'LB_CB', 'AI': 'LB_AI', 'BK': 'LB_BK',
    'CR': 'LB_CR', 'LF': 'LB_LF', 'NL': 'LB_NL', 'SA': 'LB_SA',
    'SG': 'LB_SG', 'SP': 'LB_SP', 'CJ': 'LB_CJ'
}

INCB_MAP = {
    'Linker': 'INCB_LINKER',
    'Consonant': 'INCB_CONSONANT',
    'Extend': 'INCB_EXTEND',
    'None': 'INCB_NONE'
}

def parse_ucd_file(filepath, mapping, default_enum, property_filter=None):
    ranges = []
    
    if not os.path.exists(filepath):
        print(f"Error: File not found: {filepath}")
        return []

    with open(filepath, 'r', encoding='utf-8') as f:
        for line in f:
            line = line.split('#')[0].strip()
            if not line:
                continue
            
            parts = line.split(';')
            if len(parts) < 2:
                continue
                
            codepoints = parts[0].strip()
            prop_name = parts[1].strip()
            
            # Special handling for DerivedCoreProperties (InCB)
            if property_filter == "InCB":
                if prop_name != "InCB":
                    continue
                if len(parts) < 3:
                     continue
                prop_val = parts[2].strip().split('#')[0].strip()
                if prop_val in mapping:
                    enum_val = mapping[prop_val]
                else:
                    continue
            else:
                # Standard handling
                prop_name = prop_name.split('#')[0].strip()
                if prop_name not in mapping:
                    continue
                enum_val = mapping[prop_name]
            
            if '..' in codepoints:
                start_str, end_str = codepoints.split('..')
                start = int(start_str, 16)
                end = int(end_str, 16)
            else:
                start = int(codepoints, 16)
                end = int(codepoints, 16)
            
            ranges.append((start, end, enum_val))
            
    ranges.sort(key=lambda x: x[0])
    
    # Merge contiguous ranges with same property
    merged = []
    if ranges:
        curr_start, curr_end, curr_prop = ranges[0]
        for next_start, next_end, next_prop in ranges[1:]:
            if next_start == curr_end + 1 and next_prop == curr_prop:
                curr_end = next_end
            else:
                merged.append((curr_start, curr_end, curr_prop))
                curr_start, curr_end, curr_prop = next_start, next_end, next_prop
        merged.append((curr_start, curr_end, curr_prop))
        
    return merged

def merge_ranges(ranges):
    """Sort ranges and merge contiguous ones with the same property."""
    ranges.sort(key=lambda x: x[0])
    merged = []
    if ranges:
        curr_start, curr_end, curr_prop = ranges[0]
        for next_start, next_end, next_prop in ranges[1:]:
            if next_start == curr_end + 1 and next_prop == curr_prop:
                curr_end = next_end
            elif next_start <= curr_end and next_prop == curr_prop:
                # Overlapping ranges with same property — extend
                curr_end = max(curr_end, next_end)
            else:
                merged.append((curr_start, curr_end, curr_prop))
                curr_start, curr_end, curr_prop = next_start, next_end, next_prop
        merged.append((curr_start, curr_end, curr_prop))
    return merged

def generate_ascii_table(ranges, default_enum, map_name):
    # Generate 128-byte array initialized to default
    table = [default_enum] * 128
    
    for start, end, prop in ranges:
        # Intersect range with [0, 127]
        s = max(start, 0)
        e = min(end, 127)
        
        if s <= e:
            for i in range(s, e + 1):
                table[i] = prop
                
    return table

def ranges_to_c_array(ranges, array_name):
    lines = []
    lines.append(f"const simd_range_t {array_name}[] = {{")
    
    for i, (start, end, prop) in enumerate(ranges):
        # Only output ranges starting >= 128, OR all ranges?
        # Standard approach for this refactor: 
        # ASCII is handled by table, ranges for everything else.
        # But for correctness of binary search, it's safer to include all ranges OR explicitly skip 0-127 search.
        # Since unicode_boundaries.c usually does `if (cp < 128) return table;`,
        # we can omit ranges < 128 to save space.
        
        if end < 128:
            continue
            
        real_start = max(start, 128)
        lines.append(f"    {{0x{real_start:04X}, 0x{end:04X}, {prop}}},")
        
    lines.append("};")
    lines.append(f"const size_t {array_name}_count = sizeof({array_name}) / sizeof({array_name}[0]);")
    return "\n".join(lines)

def main():
    root = Path(__file__).parent.parent
    data_dir = root / 'data' / 'ucd'
    
    grapheme_ranges = parse_ucd_file(data_dir / 'auxiliary' / 'GraphemeBreakProperty.txt', GRAPHEME_MAP, 'GRAPHEME_BREAK_OTHER')
    word_ranges = parse_ucd_file(data_dir / 'auxiliary' / 'WordBreakProperty.txt', WORD_MAP, 'WB_PROP_OTHER')
    sentence_ranges = parse_ucd_file(data_dir / 'auxiliary' / 'SentenceBreakProperty.txt', SENTENCE_MAP, 'SENTENCE_BREAK_OTHER')
    line_ranges = parse_ucd_file(data_dir / 'LineBreak.txt', LINE_MAP, 'LB_XX')
    incb_ranges = parse_ucd_file(data_dir / 'DerivedCoreProperties.txt', INCB_MAP, 'INCB_NONE', property_filter="InCB")

    # Extended_Pictographic lives in emoji-data.txt, not in GraphemeBreakProperty.txt.
    # Parse it separately and merge into grapheme + word ranges.
    emoji_ep_grapheme = parse_ucd_file(data_dir / 'emoji' / 'emoji-data.txt', GRAPHEME_MAP, 'GRAPHEME_BREAK_OTHER')
    emoji_ep_word = parse_ucd_file(data_dir / 'emoji' / 'emoji-data.txt', WORD_MAP, 'WB_PROP_OTHER')

    # Merge and re-sort
    grapheme_ranges = merge_ranges(grapheme_ranges + emoji_ep_grapheme)
    word_ranges = merge_ranges(word_ranges + emoji_ep_word)

    # Generate ASCII Tables
    ascii_grapheme = generate_ascii_table(grapheme_ranges, 'GRAPHEME_BREAK_OTHER', GRAPHEME_MAP)
    ascii_word = generate_ascii_table(word_ranges, 'WB_PROP_OTHER', WORD_MAP)
    ascii_sentence = generate_ascii_table(sentence_ranges, 'SENTENCE_BREAK_OTHER', SENTENCE_MAP)
    ascii_line = generate_ascii_table(line_ranges, 'LB_XX', LINE_MAP)

    # Generate output
    output_lines = [
        '#include "lut_boundaries.h"',
        '#include "linebreak.h"',
        '',
        '// AUTO-GENERATED by scripts/generate_boundary_tables.py',
        '// Source: Unicode 17.0.0 UCD files',
        '// DO NOT EDIT MANUALLY',
        ''
    ]
    
    # helper to format ASCII table
    def format_ascii(name, table):
        res = [f"const uint8_t {name}[128] __attribute__((aligned(64))) = {{"]
        for i in range(0, 128, 8):
            chunk = table[i:i+8]
            vals = ", ".join(chunk)
            res.append(f"    {vals}, // {i:02X}-{i+7:02X}")
        res.append("};")
        return "\n".join(res)

    output_lines.append(format_ascii("ascii_grapheme_table", ascii_grapheme))
    output_lines.append("")
    output_lines.append(format_ascii("ascii_word_table", ascii_word))
    output_lines.append("")
    output_lines.append(format_ascii("ascii_sentence_table", ascii_sentence))
    output_lines.append("")
    output_lines.append(format_ascii("ascii_line_table", ascii_line))
    output_lines.append("")
    
    output_lines.append(ranges_to_c_array(grapheme_ranges, "grapheme_break_ranges"))
    output_lines.append("")
    output_lines.append(ranges_to_c_array(word_ranges, "word_break_ranges"))
    output_lines.append("")
    output_lines.append(ranges_to_c_array(sentence_ranges, "sentence_break_ranges"))
    output_lines.append("")
    output_lines.append(ranges_to_c_array(line_ranges, "line_break_ranges"))
    output_lines.append("")
    output_lines.append(ranges_to_c_array(incb_ranges, "indic_conjunct_break_ranges"))
    output_lines.append("")

    out_file = root / 'generated' / 'lut' / 'lut_boundaries.c'
    with open(out_file, 'w') as f:
        f.write("\n".join(output_lines))
        
    print(f"Generated {out_file} ({os.path.getsize(out_file)} bytes)")

    # Generate header file
    h_file = root / 'generated' / 'lut' / 'lut_boundaries.h'
    h_lines = [
        "// AUTO-GENERATED FILE — DO NOT EDIT MANUALLY",
        "// Generator: scripts/generate_boundary_tables.py",
        "",
        "#ifndef LUT_BOUNDARIES_H",
        "#define LUT_BOUNDARIES_H",
        "",
        "#include <stddef.h>",
        "#include <stdint.h>",
        '#include "boundaries.h"',
        '#include "simd.h"',
        "",
        "#ifdef __cplusplus",
        'extern "C" {',
        "#endif",
        "",
        "// ASCII lookup tables for fastest access (0-127)",
        "extern const uint8_t ascii_grapheme_table[128];",
        "extern const uint8_t ascii_word_table[128];",
        "extern const uint8_t ascii_line_table[128];",
        "extern const uint8_t ascii_sentence_table[128];",
        "",
        "// Word break ranges for binary search",
        "extern const simd_range_t word_break_ranges[];",
        "extern const size_t word_break_ranges_count;",
        "",
        "// Sentence break ranges for binary search",
        "extern const simd_range_t sentence_break_ranges[];",
        "extern const size_t sentence_break_ranges_count;",
        "",
        "// Grapheme break ranges for binary search",
        "extern const simd_range_t grapheme_break_ranges[];",
        "extern const size_t grapheme_break_ranges_count;",
        "",
        "// Line break ranges for binary search",
        "extern const simd_range_t line_break_ranges[];",
        "extern const size_t line_break_ranges_count;",
        "",
        "// Indic Conjunct Break ranges for binary search",
        "extern const simd_range_t indic_conjunct_break_ranges[];",
        "extern const size_t indic_conjunct_break_ranges_count;",
        "",
        "#ifdef __cplusplus",
        "}",
        "#endif",
        "",
        "#endif /* LUT_BOUNDARIES_H */",
        "",
    ]
    with open(h_file, 'w') as f:
        f.write("\n".join(h_lines))
    print(f"Generated {h_file}")

if __name__ == '__main__':
    main()
