#!/usr/bin/env python3
"""
Generate UAX #24 Script Lookup Tables from Scripts.txt and ScriptExtensions.txt.

This script parses data/ucd/Scripts.txt and data/ucd/ScriptExtensions.txt
and generates generated/lut/lut_uax24_scripts.c containing:
  - ascii_script_table: O(1) lookup table for ASCII (0-127)
  - script_ranges: Sorted ranges for binary search coverage of all other codepoints
  - script_names: enum -> string name mapping
  - script_descriptions: enum -> human-readable description
  - script_extensions_data: ScriptExtensions property entries

Usage:
    python3 scripts/generate_scripts_lut.py
"""

import os
import re
import sys
from pathlib import Path
from typing import List, Tuple, Dict

# Configuration
UCD_DIR = Path("data/ucd")
OUTPUT_DIR = Path("generated/lut")
SCRIPTS_FILE = UCD_DIR / "Scripts.txt"
SCRIPT_EXTENSIONS_FILE = UCD_DIR / "ScriptExtensions.txt"
OUTPUT_FILE = OUTPUT_DIR / "lut_uax24_scripts.c"
SCRIPT_H = Path("include/types.h")
SCRIPT_ENUM_PREFIX = "DECODER_SCRIPT_"

# =============================================================================
# 4-letter ISO 15924 abbreviation -> full script name mapping
# Built from the Unicode property value aliases
# =============================================================================
SCRIPT_ALIAS_MAP = {
    "Adlm": "Adlam",
    "Aghb": "Caucasian_Albanian",
    "Ahom": "Ahom",
    "Arab": "Arabic",
    "Armi": "Imperial_Aramaic",
    "Armn": "Armenian",
    "Avst": "Avestan",
    "Bali": "Balinese",
    "Bamu": "Bamum",
    "Bass": "Bassa_Vah",
    "Batk": "Batak",
    "Beng": "Bengali",
    "Bhks": "Bhaiksuki",
    "Bopo": "Bopomofo",
    "Brah": "Brahmi",
    "Brai": "Braille",
    "Bugi": "Buginese",
    "Buhd": "Buhid",
    "Cakm": "Chakma",
    "Cans": "Canadian_Aboriginal",
    "Cari": "Carian",
    "Cham": "Cham",
    "Cher": "Cherokee",
    "Chrs": "Chorasmian",
    "Copt": "Coptic",
    "Cpmn": "Cypro_Minoan",
    "Cprt": "Cypriot",
    "Cyrl": "Cyrillic",
    "Deva": "Devanagari",
    "Diak": "Dives_Akuru",
    "Dogr": "Dogra",
    "Dsrt": "Deseret",
    "Dupl": "Duployan",
    "Egyp": "Egyptian_Hieroglyphs",
    "Elba": "Elbasan",
    "Elym": "Elymaic",
    "Ethi": "Ethiopic",
    "Gara": "Garay",
    "Geor": "Georgian",
    "Glag": "Glagolitic",
    "Gong": "Gunjala_Gondi",
    "Gonm": "Masaram_Gondi",
    "Goth": "Gothic",
    "Gran": "Grantha",
    "Grek": "Greek",
    "Gujr": "Gujarati",
    "Gukh": "Gurung_Khema",
    "Guru": "Gurmukhi",
    "Hang": "Hangul",
    "Hani": "Han",
    "Hano": "Hanunoo",
    "Hatr": "Hatran",
    "Hebr": "Hebrew",
    "Hira": "Hiragana",
    "Hluw": "Anatolian_Hieroglyphs",
    "Hmng": "Pahawh_Hmong",
    "Hmnp": "Nyiakeng_Puachue_Hmong",
    "Hung": "Old_Hungarian",
    "Ital": "Old_Italic",
    "Java": "Javanese",
    "Kali": "Kayah_Li",
    "Kana": "Katakana",
    "Kawi": "Kawi",
    "Khar": "Kharoshthi",
    "Khmr": "Khmer",
    "Khoj": "Khojki",
    "Kits": "Khitan_Small_Script",
    "Knda": "Kannada",
    "Kthi": "Kaithi",
    "Lana": "Tai_Tham",
    "Laoo": "Lao",
    "Latn": "Latin",
    "Lepc": "Lepcha",
    "Limb": "Limbu",
    "Lina": "Linear_A",
    "Linb": "Linear_B",
    "Lisu": "Lisu",
    "Lyci": "Lycian",
    "Lydi": "Lydian",
    "Mahj": "Mahajani",
    "Maka": "Makasar",
    "Mand": "Mandaic",
    "Mani": "Manichaean",
    "Marc": "Marchen",
    "Medf": "Medefaidrin",
    "Mend": "Mende_Kikakui",
    "Mero": "Meroitic_Cursive",
    "Mlym": "Malayalam",
    "Modi": "Modi",
    "Mong": "Mongolian",
    "Mroo": "Mro",
    "Mtei": "Meetei_Mayek",
    "Mult": "Multani",
    "Mymr": "Myanmar",
    "Nagm": "Nag_Mundari",
    "Nand": "Nandinagari",
    "Narb": "Old_North_Arabian",
    "Nbat": "Nabataean",
    "Newa": "Newa",
    "Nkoo": "Nko",
    "Nshu": "Nushu",
    "Ogam": "Ogham",
    "Olck": "Ol_Chiki",
    "Onao": "Ol_Onal",
    "Orkh": "Old_Turkic",
    "Orya": "Oriya",
    "Osge": "Osage",
    "Osma": "Osmanya",
    "Ougr": "Old_Uyghur",
    "Palm": "Palmyrene",
    "Pauc": "Pau_Cin_Hau",
    "Perm": "Old_Permic",
    "Phag": "Phags_Pa",
    "Phli": "Inscriptional_Pahlavi",
    "Phlp": "Psalter_Pahlavi",
    "Phnx": "Phoenician",
    "Plrd": "Miao",
    "Prti": "Inscriptional_Parthian",
    "Rjng": "Rejang",
    "Rohg": "Hanifi_Rohingya",
    "Runr": "Runic",
    "Samr": "Samaritan",
    "Sarb": "Old_South_Arabian",
    "Saur": "Saurashtra",
    "Sgnw": "SignWriting",
    "Shaw": "Shavian",
    "Shrd": "Sharada",
    "Sidd": "Siddham",
    "Sind": "Khudawadi",
    "Sinh": "Sinhala",
    "Sogd": "Sogdian",
    "Sora": "Sora_Sompeng",
    "Soyo": "Soyombo",
    "Sund": "Sundanese",
    "Sunu": "Sunuwar",
    "Sylo": "Syloti_Nagri",
    "Syrc": "Syriac",
    "Tagb": "Tagbanwa",
    "Takr": "Takri",
    "Tale": "Tai_Le",
    "Talu": "New_Tai_Lue",
    "Taml": "Tamil",
    "Tang": "Tangut",
    "Tavt": "Tai_Viet",
    "Telu": "Telugu",
    "Tfng": "Tifinagh",
    "Tglg": "Tagalog",
    "Thaa": "Thaana",
    "Thai": "Thai",
    "Tibt": "Tibetan",
    "Tirh": "Tirhuta",
    "Tnsa": "Tangsa",
    "Todr": "Todhri",
    "Toto": "Toto",
    "Tutg": "Tulu_Tigalari",
    "Ugar": "Ugaritic",
    "Vaii": "Vai",
    "Vith": "Vithkuqi",
    "Wara": "Warang_Citi",
    "Wcho": "Wancho",
    "Xpeo": "Old_Persian",
    "Xsux": "Cuneiform",
    "Yezi": "Yezidi",
    "Yiii": "Yi",
    "Zanb": "Zanabazar_Square",
    "Bref": "Beria_Erfe",
    "Tayo": "Tai_Yo",
    "Sidt": "Sidetic",
    "Krai": "Kirat_Rai",
    "Onay": "Oney",
    "Gukh": "Gurung_Khema",
    "Tols": "Tolong_Siki",
    "Titu": "Titus",
    "Aran": "Ara_Nauz",
}

# Special mappings if enum names don't match UPPERCASE(script_name)
SCRIPT_NAME_MAP = {
    "Old_Italic": "OLD_ITALIC",
    "Canadian_Aboriginal": "CANADIAN_ABORIGINAL",
    "Meroitic_Cursive": "MEROITIC_CURSIVE",
    "Meroitic_Hieroglyphs": "MEROITIC_HIEROGLYPHS",
    "Sora_Sompeng": "SORA_SOMPENG",
    "Caucasian_Albanian": "CAUCASIAN_ALBANIAN",
    "Bassa_Vah": "BASSA_VAH",
    "Mende_Kikakui": "MENDE_KIKAKUI",
    "Old_North_Arabian": "OLD_NORTH_ARABIAN",
    "Old_Permic": "OLD_PERMIC",
    "Pahawh_Hmong": "PAHAWH_HMONG",
    "Pau_Cin_Hau": "PAU_CIN_HAU",
    "Psalter_Pahlavi": "PSALTER_PAHLAVI",
    "Warang_Citi": "WARANG_CITI",
    "Anatolian_Hieroglyphs": "ANATOLIAN_HIEROGLYPHS",
    "Old_Hungarian": "OLD_HUNGARIAN",
    "Masaram_Gondi": "MASARAM_GONDI",
    "Zanabazar_Square": "ZANABAZAR_SQUARE",
    "Gunjala_Gondi": "GUNJALA_GONDI",
    "Hanifi_Rohingya": "HANIFI_ROHINGYA",
    "Old_Sogdian": "OLD_SOGDIAN",
    "Nyiakeng_Puachue_Hmong": "NYIAKENG_PUACHUE_HMONG",
    "Dives_Akuru": "DIVES_AKURU",
    "Khitan_Small_Script": "KHITAN_SMALL_SCRIPT",
    "Tai_Le": "TAI_LE",
    "New_Tai_Lue": "NEW_TAI_LUE",
    "Syloti_Nagri": "SYLOTI_NAGRI",
    "Old_Persian": "OLD_PERSIAN",
    "Old_South_Arabian": "OLD_SOUTH_ARABIAN",
    "Inscriptional_Parthian": "INSCRIPTIONAL_PARTHIAN",
    "Inscriptional_Pahlavi": "INSCRIPTIONAL_PAHLAVI",
    "Old_Turkic": "OLD_TURKIC",
    "Tai_Tham": "TAI_THAM",
    "Tai_Viet": "TAI_VIET",
    "Egyptian_Hieroglyphs": "EGYPTIAN_HIEROGLYPHS",
    "Meetei_Mayek": "MEETEI_MAYEK",
    "Imperial_Aramaic": "IMPERIAL_ARAMAIC",
    "Linear_A": "LINEAR_A",
    "Linear_B": "LINEAR_B",
    "SignWriting": "SIGNWRITING",
    "Cypro_Minoan": "CYPRO_MINOAN",
    "Old_Uyghur": "OLD_UYGHUR",
    "Katakana_or_Hiragana": "KATAKANA_OR_HIRAGANA",
    "Nag_Mundari": "NAG_MUNDARI",
    "Ol_Chiki": "OL_CHIKI",
    "Ol_Onal": "OL_ONAL",
    "Phags_Pa": "PHAGS_PA",
    "Bassa_Vah": "BASSA_VAH",
    "Tolong_Siki": "TOLONG_SIKI",
    "Tulu_Tigalari": "TULU_TIGALARI",
    "Gurung_Khema": "GURUNG_KHEMA",
    "Kirat_Rai": "KIRAT_RAI",
    "Ara_Nauz": "ARA_NAUZ",
    "Beria_Erfe": "BERIA_ERFE",
    "Tai_Yo": "TAI_YO",
    "Sora_Sompeng": "SORA_SOMPENG",
}


def to_enum_name(script_name: str) -> str:
    """Convert script name from UCD to enum name."""
    if script_name in SCRIPT_NAME_MAP:
        return f"{SCRIPT_ENUM_PREFIX}{SCRIPT_NAME_MAP[script_name]}"
    
    # Default conversion: CamelCase -> UPPER_CASE
    s1 = re.sub('(.)([A-Z][a-z]+)', r'\1_\2', script_name)
    suffix = re.sub('([a-z0-9])([A-Z])', r'\1_\2', s1).upper()
    
    # Handle specific replacements if regex wasn't enough
    suffix = suffix.replace('__', '_')
    return f"{SCRIPT_ENUM_PREFIX}{suffix}"


def parse_enum_from_header() -> List[str]:
    """Parse the enum values from types.h to get the canonical ordering."""
    enums = []
    if not SCRIPT_H.exists():
        print(f"Error: {SCRIPT_H} not found.")
        sys.exit(1)
    
    in_enum = False
    with open(SCRIPT_H, 'r') as f:
        for line in f:
            stripped = line.strip()
            if 'typedef enum {' in stripped or 'DECODER_SCRIPT_UNKNOWN' in stripped:
                in_enum = True
            if in_enum:
                if '} decoder_script_t;' in stripped:
                    break
                # Match enum values like DECODER_SCRIPT_LATIN,
                m = re.match(r'(DECODER_SCRIPT_\w+)', stripped)
                if m:
                    name = m.group(1)
                    if name != 'DECODER_SCRIPT_COUNT':
                        enums.append(name)
    
    return enums


def enum_to_display_name(enum_val: str) -> str:
    """Convert DECODER_SCRIPT_FOO_BAR to 'Foo_Bar'."""
    suffix = enum_val.replace(SCRIPT_ENUM_PREFIX, '')
    parts = suffix.split('_')
    return '_'.join(p.capitalize() for p in parts)


def enum_to_description(enum_val: str) -> str:
    """Convert DECODER_SCRIPT_FOO_BAR to 'Foo Bar script'."""
    suffix = enum_val.replace(SCRIPT_ENUM_PREFIX, '')
    parts = suffix.split('_')
    name = ' '.join(p.capitalize() for p in parts)
    
    # Special descriptions for certain scripts
    specials = {
        'UNKNOWN': 'Unknown script',
        'COMMON': 'Common characters',
        'INHERITED': 'Inherited characters',
    }
    if suffix in specials:
        return specials[suffix]
    
    return f"{name} script"


def parse_scripts() -> List[Tuple[int, int, str]]:
    """Parse Scripts.txt and return list of (start, end, script_name)."""
    ranges = []
    
    if not SCRIPTS_FILE.exists():
        print(f"Error: {SCRIPTS_FILE} not found.")
        sys.exit(1)

    print(f"Parsing {SCRIPTS_FILE}...")
    
    with open(SCRIPTS_FILE, 'r', encoding='utf-8') as f:
        for line in f:
            line = line.split('#')[0].strip()
            if not line:
                continue
            
            parts = line.split(';')
            if len(parts) < 2:
                continue
            
            range_str = parts[0].strip()
            script_name = parts[1].strip()
            
            if '..' in range_str:
                start_str, end_str = range_str.split('..')
                start = int(start_str, 16)
                end = int(end_str, 16)
            else:
                start = int(range_str, 16)
                end = start
                
            ranges.append((start, end, script_name))
            
    ranges.sort(key=lambda x: x[0])
    return ranges


def merge_ranges(ranges: List[Tuple[int, int, str]]) -> List[Tuple[int, int, str]]:
    """Merge adjacent ranges with the same script."""
    if not ranges:
        return []
        
    merged = []
    current_start, current_end, current_script = ranges[0]
    
    for start, end, script in ranges[1:]:
        if start == current_end + 1 and script == current_script:
            current_end = end
        else:
            merged.append((current_start, current_end, current_script))
            current_start, current_end, current_script = start, end, script
            
    merged.append((current_start, current_end, current_script))
    return merged


def parse_script_extensions() -> List[Tuple[int, int, List[str]]]:
    """Parse ScriptExtensions.txt and return list of (start, end, [script_names])."""
    entries = []
    
    if not SCRIPT_EXTENSIONS_FILE.exists():
        print(f"Warning: {SCRIPT_EXTENSIONS_FILE} not found, skipping extensions.")
        return []

    print(f"Parsing {SCRIPT_EXTENSIONS_FILE}...")
    
    with open(SCRIPT_EXTENSIONS_FILE, 'r', encoding='utf-8') as f:
        for line in f:
            line = line.split('#')[0].strip()
            if not line:
                continue
            
            parts = line.split(';')
            if len(parts) < 2:
                continue
            
            range_str = parts[0].strip()
            aliases_str = parts[1].strip()
            
            if '..' in range_str:
                start_str, end_str = range_str.split('..')
                start = int(start_str, 16)
                end = int(end_str, 16)
            else:
                start = int(range_str, 16)
                end = start
            
            # Parse aliases
            aliases = aliases_str.split()
            script_names = []
            for alias in aliases:
                if alias in SCRIPT_ALIAS_MAP:
                    script_names.append(SCRIPT_ALIAS_MAP[alias])
                else:
                    print(f"  Warning: Unknown script alias '{alias}' at 0x{start:04X}")
                    script_names.append(alias)
            
            entries.append((start, end, script_names))
    
    entries.sort(key=lambda x: x[0])
    return entries


def generate_c_source(merged_ranges: List[Tuple[int, int, str]],
                      enums: List[str],
                      extensions: List[Tuple[int, int, List[str]]]):
    """Generate the C source file."""
    
    # 1. Generate ASCII Table
    ascii_script_enums = [f"{SCRIPT_ENUM_PREFIX}UNKNOWN"] * 128
    
    for start, end, script in merged_ranges:
        if start >= 128:
            continue
        limit = min(end, 127)
        enum_val = to_enum_name(script)
        for i in range(start, limit + 1):
            ascii_script_enums[i] = enum_val

    # 2. Find max extensions per entry
    max_ext = 8
    for _, _, scripts in extensions:
        if len(scripts) > max_ext:
            max_ext = len(scripts)
    # Cap at 16 for the struct definition
    max_ext = min(max_ext, 16)
    
    OUTPUT_FILE.parent.mkdir(parents=True, exist_ok=True)
    
    print(f"Generating {OUTPUT_FILE}...")
    with open(OUTPUT_FILE, 'w', encoding='utf-8') as f:
        f.write("// =============================================================================\n")
        f.write("// AUTO-GENERATED FILE - DO NOT EDIT MANUALLY\n")
        f.write("// Generated by: scripts/generate_scripts_lut.py\n")
        f.write("// Source: data/ucd/Scripts.txt, data/ucd/ScriptExtensions.txt\n")
        f.write("// =============================================================================\n\n")
        
        f.write('#include "lut_uax24_scripts.h"\n\n')
        
        # --- ASCII Table ---
        f.write("// Fast lookup table for ASCII characters (0x00-0x7F)\n")
        f.write("const uint8_t ascii_script_table[128] = {\n")
        for i in range(0, 128, 4):
            items = ascii_script_enums[i:i+4]
            line = "    " + ", ".join(items) + ","
            f.write(line + "\n")
        f.write("};\n\n")
        
        f.write("// Sorted script ranges for binary search (simd_range_t: value = script_t)\n")
        f.write("const simd_range_t script_ranges[] = {\n")
        
        for start, end, script in merged_ranges:
            if end < 128:
                pass  # Keep everything for fallback
            enum_name = to_enum_name(script)
            f.write(f"    {{0x{start:04X}, 0x{end:04X}, (uint32_t){enum_name}}},\n")
            
        f.write("};\n\n")

        # 2-stage index for O(1) sub-range lookup
        f.write("// =============================================================================\n")
        f.write("// 2-Stage LUT Index (indexed by cp >> 8)\n")
        f.write("// =============================================================================\n\n")
        f.write("const uint16_t script_stage1_start[4352] = {\n")
        start_array = []
        end_array = []
        
        for i in range(4352):
            block_min = i << 8
            block_max = block_min + 255
            
            start_idx = 0
            for row in range(len(merged_ranges)):
                if merged_ranges[row][1] >= block_min:
                    start_idx = row
                    break
            
            end_idx = len(merged_ranges)
            for row in range(start_idx, len(merged_ranges)):
                if merged_ranges[row][0] > block_max:
                    end_idx = row
                    break
                    
            start_array.append(start_idx)
            end_array.append(end_idx)
            
        for i in range(0, 4352, 16):
            items = [str(x) for x in start_array[i:i+16]]
            f.write("    " + ", ".join(items) + ",\n")
        f.write("};\n\n")
        
        f.write("const uint16_t script_stage1_end[4352] = {\n")
        for i in range(0, 4352, 16):
            items = [str(x) for x in end_array[i:i+16]]
            f.write("    " + ", ".join(items) + ",\n")
        f.write("};\n\n")
        f.write(f"const size_t script_ranges_count = {len(merged_ranges)};\n\n")
        
        # --- Script Names ---
        f.write("// =============================================================================\n")
        f.write("// Script Name Mappings (indexed by enum value)\n")
        f.write("// =============================================================================\n\n")
        
        f.write(f"const char *script_names[{len(enums)}] = {{\n")
        for i, enum_val in enumerate(enums):
            name = enum_to_display_name(enum_val)
            comma = "," if i < len(enums) - 1 else ""
            f.write(f'    "{name}"{comma}\n')
        f.write("};\n\n")
        
        f.write(f"const size_t script_names_count = {len(enums)};\n\n")
        
        # --- Script Descriptions ---
        f.write("// =============================================================================\n")
        f.write("// Script Descriptions (indexed by enum value)\n")
        f.write("// =============================================================================\n\n")
        
        f.write(f"const char *script_descriptions[{len(enums)}] = {{\n")
        for i, enum_val in enumerate(enums):
            desc = enum_to_description(enum_val)
            comma = "," if i < len(enums) - 1 else ""
            f.write(f'    "{desc}"{comma}\n')
        f.write("};\n\n")
        
        f.write(f"const size_t script_descriptions_count = {len(enums)};\n\n")
        
        # --- Script Extensions ---
        f.write("// =============================================================================\n")
        f.write("// Script Extensions Data (from ScriptExtensions.txt)\n")
        f.write("// =============================================================================\n\n")
        
        # Expand ranges into individual entries
        ext_entries = []
        for start, end, scripts in extensions:
            for cp in range(start, end + 1):
                enum_names = []
                for s in scripts:
                    enum_names.append(to_enum_name(s))
                ext_entries.append((cp, enum_names))
        
        f.write(f"const script_extension_entry_t script_extensions_data[{len(ext_entries)}] = {{\n")
        for i, (cp, enum_names) in enumerate(ext_entries):
            scripts_arr = ", ".join(enum_names[:8])
            count = min(len(enum_names), 8)
            # Pad to 8 if needed
            if count < 8:
                scripts_arr += ", 0" * (8 - count)
            comma = "," if i < len(ext_entries) - 1 else ""
            f.write(f"    {{0x{cp:04X}, {{{scripts_arr}}}, {count}}}{comma}\n")
        f.write("};\n\n")
        
        f.write(f"const size_t script_extensions_data_count = {len(ext_entries)};\n")

    print(f"Generated {OUTPUT_FILE} with:")
    print(f"  - {len(merged_ranges)} script ranges")
    print(f"  - {len(enums)} script names/descriptions")
    print(f"  - {len(ext_entries)} script extension entries")


def generate_h_file():
    """Generate the header file for script lookup tables."""
    h_file = OUTPUT_DIR / "lut_uax24_scripts.h"
    h_lines = [
        "// =============================================================================",
        "// AUTO-GENERATED FILE — DO NOT EDIT MANUALLY",
        "// Generator: scripts/generate_scripts_lut.py",
        "// =============================================================================",
        "",
        "#ifndef LUT_UAX24_SCRIPTS_H",
        "#define LUT_UAX24_SCRIPTS_H",
        "",
        "#include <stddef.h>",
        "#include <stdint.h>",
        '#include "scripts.h"',
        "",
        '#include "simd.h"',
        "",
        "#ifdef __cplusplus",
        'extern "C" {',
        "#endif",
        "",
        "// Main script range table — sorted by start codepoint, binary search O(log n)",
        "// simd_range_t: value = script_t cast to uint32_t",
        "extern const simd_range_t script_ranges[];",
        "extern const size_t script_ranges_count;",
        "",
        "// ASCII fast-path lookup — O(1) for codepoints 0x00-0x7F",
        "extern const uint8_t ascii_script_table[128];",
        "",
        "// 2-stage LUT for script ranges (indexed by cp >> 8)",
        "extern const uint16_t script_stage1_start[4352];",
        "extern const uint16_t script_stage1_end[4352];",
        "",
        "// Script names indexed by enum value",
        "extern const char *script_names[];",
        "extern const size_t script_names_count;",
        "",
        "// Human-readable descriptions indexed by enum value",
        "extern const char *script_descriptions[];",
        "extern const size_t script_descriptions_count;",
        "",
        "// Script Extensions Data",
        "extern const script_extension_entry_t script_extensions_data[];",
        "extern const size_t script_extensions_data_count;",
        "",
        "#ifdef __cplusplus",
        "}",
        "#endif",
        "",
        "#endif /* LUT_UAX24_SCRIPTS_H */",
        "",
    ]
    with open(h_file, 'w') as f:
        f.write('\n'.join(h_lines))
    print(f"Generated {h_file}")


if __name__ == "__main__":
    enums = parse_enum_from_header()
    print(f"Found {len(enums)} enum values in {SCRIPT_H}")
    
    ranges = parse_scripts()
    merged = merge_ranges(ranges)
    
    extensions = parse_script_extensions()
    
    generate_c_source(merged, enums, extensions)
    generate_h_file()
    print("Done.")
