#!/usr/bin/env python3
"""
Generate Case Mapping Lookup Tables from UCD

Sources:
  - data/ucd/UnicodeData.txt   → Simple_Uppercase (field 12), Simple_Lowercase (field 13), Simple_Titlecase (field 14)
  - data/ucd/CaseFolding.txt   → Case folding (types C and S = simple folding)

Output:
  - generated/lut/lut_casemapping.c
  - generated/lut/lut_casemapping.h
"""

import os
import sys
from pathlib import Path

# Bit flag to indicate that the field contains an offset/len to a multi-char prototype pool.
# We'll use bit 31 as the flag, bits 24-30 for length (up to 127 chars), and 0-23 for offset.
MULTICHAR_FLAG = 0x80000000

SCRIPT_DIR = Path(__file__).parent
PROJECT_DIR = SCRIPT_DIR.parent
UCD_DIR = PROJECT_DIR / "data" / "ucd"
OUTPUT_DIR = PROJECT_DIR / "generated" / "lut"


# =============================================================================
# FNV-1a Hash for perfect hash table
# =============================================================================

def _fnv_hash_single(seed, key):
    h = seed
    h = ((h ^ (key & 0xFFFF)) * 0x01000193) & 0xFFFFFFFF
    h = ((h ^ (key >> 16)) * 0x01000193) & 0xFFFFFFFF
    return h


def find_single_key_hash(entries, key_fn, label=""):
    """Find hash for single-key entries.
    key_fn: function to extract key from entry.
    Returns (table_size, seed, max_probe, table) or None."""
    n = len(entries)
    for size_mult in [2, 3, 4]:
        table_size = 1
        while table_size < n * size_mult:
            table_size *= 2

        best_seed = None
        best_max_probe = 999

        for seed in range(1, 300):
            table = [None] * table_size
            max_probe = 0
            ok = True

            for entry in entries:
                h = _fnv_hash_single(seed, key_fn(entry))
                slot = h % table_size
                probe = 0
                while table[slot] is not None and probe < table_size:
                    slot = (slot + 1) % table_size
                    probe += 1
                if probe >= table_size:
                    ok = False
                    break
                max_probe = max(max_probe, probe)
                table[slot] = entry

            if ok and max_probe < best_max_probe:
                best_seed = seed
                best_max_probe = max_probe
                if best_max_probe <= 4:
                    break

        if best_seed is not None and best_max_probe <= 10:
            table = [None] * table_size
            for entry in entries:
                h = _fnv_hash_single(best_seed, key_fn(entry))
                slot = h % table_size
                while table[slot] is not None:
                    slot = (slot + 1) % table_size
                table[slot] = entry
            print(f"  {label} hash: size={table_size}, seed={best_seed}, max_probe={best_max_probe}")
            return table_size, best_seed, best_max_probe, table

    print(f"  WARNING: {label} hash generation failed!")
    return None


def parse_unicode_data(filepath):
    """Parse UnicodeData.txt for simple case mappings.
    
    Fields (;-delimited):
      0: Codepoint
      12: Simple_Uppercase_Mapping
      13: Simple_Lowercase_Mapping  
      14: Simple_Titlecase_Mapping
    """
    mappings = {}
    
    with open(filepath, 'r') as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            
            fields = line.split(';')
            if len(fields) < 15:
                continue
            
            cp = int(fields[0], 16)
            upper = int(fields[12], 16) if fields[12] else 0
            lower = int(fields[13], 16) if fields[13] else 0
            title = int(fields[14], 16) if fields[14] else 0
            
            # Only store if there's an actual mapping
            if upper or lower or title:
                mappings[cp] = {
                    'upper': upper if upper else cp,
                    'lower': lower if lower else cp,
                    'title': title if title else (upper if upper else cp),
                }
    
    return mappings


def parse_case_folding(filepath):
    """Parse CaseFolding.txt for simple case folding.
    
    Format: <code>; <status>; <mapping>; # <name>
    Status:
      C = common case folding (simple)
      S = simple case folding (when different from C)
      F = full case folding (multi-char, skip for simple)
      T = turkic case folding (special, skip for default)
    """
    folding = {}
    
    with open(filepath, 'r') as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            
            parts = line.split(';')
            if len(parts) < 3:
                continue
            
            cp = int(parts[0].strip(), 16)
            status = parts[1].strip()
            
            # Simple folding (C, S) AND Full folding (F)
            if status in ('C', 'S', 'F'):
                mapping_str = parts[2].strip()
                fold_cps = [int(x, 16) for x in mapping_str.split()]
                # Prefer Full over Simple if they overlap (we generally take F overriding others if dict is updated sequentially
                # Actually, Status 'F' is the full version. If cp is in simple, it might be overwritten by 'F'.
                folding[cp] = fold_cps
    
    return folding


def parse_special_casing(filepath):
    """Parse SpecialCasing.txt for multi-character mappings."""
    special = {}
    if not os.path.exists(filepath):
        return special

    with open(filepath, 'r') as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            
            # Format: code; lower; title; upper; (conditions)
            parts = [p.strip() for p in line.split(';')]
            if len(parts) < 4:
                continue
                
            # If there are context or locale conditions, we skip them for default mapping
            if len(parts) > 4 and parts[4] and not parts[4].startswith('#'):
                continue
            
            cp = int(parts[0], 16)
            lower = [int(x, 16) for x in parts[1].split()]
            title = [int(x, 16) for x in parts[2].split()]
            upper = [int(x, 16) for x in parts[3].split()]
            
            special[cp] = {
                'upper': upper,
                'lower': lower,
                'title': title
            }
            
    return special


def merge_mappings(unicode_data, case_folding, special_casing):
    """Merge all case mappings into a single table."""
    all_cps = set(unicode_data.keys()) | set(case_folding.keys()) | set(special_casing.keys())
    
    entries = []
    for cp in sorted(all_cps):
        ud = unicode_data.get(cp, {})
        sc = special_casing.get(cp, {})
        
        upper = sc.get('upper', ud.get('upper', cp))
        lower = sc.get('lower', ud.get('lower', cp))
        title = sc.get('title', ud.get('title', cp))
        fold = case_folding.get(cp, lower)  # Fall back to lower
        
        # Only emit if something actually changes from identity
        def is_identity(x, c):
            if isinstance(x, list):
                return len(x) == 1 and x[0] == c
            return x == c
            
        if is_identity(upper, cp) and is_identity(lower, cp) and is_identity(title, cp) and is_identity(fold, cp):
            continue
        
        entries.append((cp, upper, lower, title, fold))
    
    return entries


def generate_c_files(entries):
    """Generate lut_casemapping.c and lut_casemapping.h"""
    
    # Separate ASCII (0-127) and non-ASCII entries
    ascii_entries = {}
    non_ascii = []
    
    for cp, upper, lower, title, fold in entries:
        if cp < 128:
            ascii_entries[cp] = (upper, lower, title, fold)
        else:
            non_ascii.append((cp, upper, lower, title, fold))
    
    # === Generate header ===
    header = f"""#ifndef LUT_CASEMAPPING_H
#define LUT_CASEMAPPING_H

#include <stdint.h>
#include <stddef.h>

// AUTO-GENERATED by scripts/generate_case_tables.py
// Source: Unicode 16.0.0 UCD files (UnicodeData.txt, CaseFolding.txt)
// DO NOT EDIT MANUALLY

// Case mapping entry for hash/binary search
typedef struct {{
    uint32_t codepoint;
    uint32_t uppercase;
    uint32_t lowercase;
    uint32_t titlecase;
    uint32_t casefold;
}} case_mapping_entry_t;

// ASCII case mapping tables (0-127), 0 = no mapping (identity)
extern const uint32_t ascii_to_upper[128];
extern const uint32_t ascii_to_lower[128];
extern const uint32_t ascii_to_title[128];
extern const uint32_t ascii_to_fold[128];

// Non-ASCII case mappings (sorted by codepoint, legacy)
extern const case_mapping_entry_t case_mapping_table[];
extern const size_t case_mapping_table_count;

// Perfect hash table for O(1) non-ASCII case mapping lookup
extern const uint32_t case_hash_seed;
extern const size_t case_hash_size;
extern const uint32_t case_hash_max_probe;
extern const case_mapping_entry_t case_hash_table[];

// Case mapping prototype pool for multi-codepoint mappings
extern const uint32_t case_mapping_pool[];
extern const size_t case_mapping_pool_count;

#endif /* LUT_CASEMAPPING_H */
"""
    
    lines = []
    
    # Pack prototypes logic
    pool = []
    def encode_mapping(mapping):
        if isinstance(mapping, list) and len(mapping) > 1:
            offset = len(pool)
            length = len(mapping)
            pool.extend(mapping)
            return MULTICHAR_FLAG | (length << 24) | offset
        elif isinstance(mapping, list):
            return mapping[0] if mapping else 0
        else:
            return mapping

    ascii_entries = {}
    non_ascii = []
    
    for cp, upper, lower, title, fold in entries:
        if cp < 128:
            # ASCII is always 1-to-1
            u = upper if not isinstance(upper, list) else upper[0]
            l = lower if not isinstance(lower, list) else lower[0]
            t = title if not isinstance(title, list) else title[0]
            f = fold if not isinstance(fold, list) else fold[0]
            ascii_entries[cp] = (u, l, t, f)
        else:
            e_upper = encode_mapping(upper)
            e_lower = encode_mapping(lower)
            e_title = encode_mapping(title)
            e_fold = encode_mapping(fold)
            non_ascii.append((cp, e_upper, e_lower, e_title, e_fold))

    # === Generate source ===
    lines = []
    lines.append('#include "lut_casemapping.h"')
    lines.append('')
    lines.append('// AUTO-GENERATED by scripts/generate_case_tables.py')
    lines.append('// Source: Unicode 16.0.0 UCD files (UnicodeData.txt, CaseFolding.txt)')
    lines.append('// DO NOT EDIT MANUALLY')
    lines.append('')
    
    # ASCII tables - 4 separate flat arrays for cache-friendliness
    for table_name, field_idx, label in [
        ('ascii_to_upper', 0, 'Uppercase'),
        ('ascii_to_lower', 1, 'Lowercase'),
        ('ascii_to_title', 2, 'Titlecase'),
        ('ascii_to_fold',  3, 'Case Fold'),
    ]:
        lines.append(f'// ASCII {label} mapping (0 = identity/no mapping)')
        lines.append(f'const uint32_t {table_name}[128] = {{')
        
        row = []
        for i in range(128):
            if i in ascii_entries:
                val = ascii_entries[i][field_idx]
                if val == i:
                    row.append('0')
                else:
                    row.append(f'0x{val:04X}')
            else:
                row.append('0')
            
            if len(row) == 16:
                lines.append(f'    {", ".join(row)},  // 0x{i-15:02X}-0x{i:02X}')
                row = []
        
        if row:
            lines.append(f'    {", ".join(row)}')
        
        lines.append('};')
        lines.append('')
    
    # Non-ASCII table
    lines.append(f'// Non-ASCII case mappings ({len(non_ascii)} entries, sorted by codepoint)')
    lines.append('const case_mapping_entry_t case_mapping_table[] = {')
    
    for cp, upper, lower, title, fold in non_ascii:
        lines.append(f'    {{0x{cp:04X}, 0x{upper:04X}, 0x{lower:04X}, 0x{title:04X}, 0x{fold:04X}}},')
    
    lines.append('};')
    lines.append(f'const size_t case_mapping_table_count = sizeof(case_mapping_table) / sizeof(case_mapping_table[0]);')
    lines.append('')
    
    # --- Perfect hash table ---
    print(f"🔑 Building perfect hash for {len(non_ascii)} non-ASCII case mappings...")
    hash_result = find_single_key_hash(non_ascii, key_fn=lambda e: e[0], label="case_mapping")
    
    if hash_result:
        ts, seed, mp, ht = hash_result
        lines.append(f'// Case Mapping Perfect Hash Table (size={ts}, seed={seed}, max_probe={mp})')
        lines.append(f'const uint32_t case_hash_seed = {seed};')
        lines.append(f'const size_t case_hash_size = {ts};')
        lines.append(f'const uint32_t case_hash_max_probe = {mp};')
        lines.append('')
        lines.append(f'const case_mapping_entry_t case_hash_table[{ts}] = {{')
        for i, entry in enumerate(ht):
            if entry:
                cp, upper, lower, title, fold = entry
                lines.append(f'    {{0x{cp:04X}, 0x{upper:04X}, 0x{lower:04X}, 0x{title:04X}, 0x{fold:04X}}},')
            else:
                lines.append(f'    {{0, 0, 0, 0, 0}},')
        lines.append('};')
    else:
        lines.append('const uint32_t case_hash_seed = 0;')
        lines.append('const size_t case_hash_size = 0;')
        lines.append('const uint32_t case_hash_max_probe = 0;')
    lines.append('')
    
    # Pool table
    lines.append(f'// Multi-character prototypes pool ({len(pool)} codepoints)')
    lines.append('const uint32_t case_mapping_pool[] = {')
    
    row = []
    for val in pool:
        row.append(f'0x{val:04X}')
        if len(row) == 8:
            lines.append(f'    {", ".join(row)},')
            row = []
    if row:
        lines.append(f'    {", ".join(row)},')
        
    lines.append('};')
    lines.append('const size_t case_mapping_pool_count = sizeof(case_mapping_pool) / sizeof(case_mapping_pool[0]);')
    lines.append('')
    
    return header, '\n'.join(lines) + '\n'


def main():
    unicode_data_path = UCD_DIR / "UnicodeData.txt"
    case_folding_path = UCD_DIR / "CaseFolding.txt"
    
    if not unicode_data_path.exists():
        print(f"ERROR: {unicode_data_path} not found", file=sys.stderr)
        print("Run 'make download-ucd' first", file=sys.stderr)
        sys.exit(1)
    
    if not case_folding_path.exists():
        print(f"ERROR: {case_folding_path} not found", file=sys.stderr)
        sys.exit(1)
    
    print("📖 Parsing UnicodeData.txt...")
    unicode_data = parse_unicode_data(unicode_data_path)
    print(f"   Found {len(unicode_data)} codepoints with case mappings")
    
    print("📖 Parsing CaseFolding.txt...")
    case_folding = parse_case_folding(case_folding_path)
    print(f"   Found {len(case_folding)} case folding entries")
    
    special_casing_path = UCD_DIR / "SpecialCasing.txt"
    print("📖 Parsing SpecialCasing.txt...")
    special_casing = parse_special_casing(special_casing_path)
    print(f"   Found {len(special_casing)} special casing entries")
    
    print("🔗 Merging mappings...")
    entries = merge_mappings(unicode_data, case_folding, special_casing)
    print(f"   Total unique entries: {len(entries)}")
    
    ascii_count = sum(1 for cp, *_ in entries if cp < 128)
    non_ascii_count = len(entries) - ascii_count
    print(f"   ASCII: {ascii_count}, Non-ASCII: {non_ascii_count}")
    
    print("📝 Generating C files...")
    header, source = generate_c_files(entries)
    
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    
    header_path = OUTPUT_DIR / "lut_casemapping.h"
    source_path = OUTPUT_DIR / "lut_casemapping.c"
    
    with open(header_path, 'w') as f:
        f.write(header)
    print(f"   ✅ {header_path}")
    
    with open(source_path, 'w') as f:
        f.write(source)
    
    # Size estimate
    source_size = os.path.getsize(source_path)
    data_size = non_ascii_count * 20  # 5 × uint32_t per entry
    print(f"   ✅ {source_path} ({source_size:,} bytes source, ~{data_size:,} bytes data)")
    
    print(f"\n🎉 Case mapping tables generated successfully!")
    print(f"   {non_ascii_count} non-ASCII entries × 20 bytes = {data_size:,} bytes runtime data")


if __name__ == '__main__':
    main()
