
import os
import re

# Paths
INPUT_DIR = "data/ucd"
OUTPUT_FILE = "generated/lut/lut_uax15_normalization.c"

# Data structures
decompositions = {}  # cp -> [mapping] (canonical)
compat_decompositions = {} # cp -> [mapping] (compatibility)
canonical_classes = {} # cp -> ccc
composition_exclusions = set()


def parse_codepoint_spec(spec):
    """Expand a UCD codepoint or range token into integer codepoints."""
    spec = spec.strip()
    if not spec:
        return []

    if '..' in spec:
        start, end = spec.split('..', 1)
        return range(int(start, 16), int(end, 16) + 1)

    return [int(spec, 16)]

def parse_unicode_data():
    print("Parsing UnicodeData.txt...")
    with open(os.path.join(INPUT_DIR, "UnicodeData.txt"), 'r') as f:
        for line in f:
            parts = line.strip().split(';')
            if len(parts) < 6: continue
            
            code = parts[0]
            name = parts[1]
            ccc = int(parts[3])
            decomp_str = parts[5]
            
            cp = int(code, 16)
            
            if ccc != 0:
                canonical_classes[cp] = ccc
                
            if decomp_str:
                is_compat = decomp_str.startswith('<')
                mapping_parts = decomp_str.split(' ')
                mapping = []
                for part in mapping_parts:
                    if part.startswith('<'): continue
                    mapping.append(int(part, 16))
                
                if is_compat:
                    compat_decompositions[cp] = mapping
                else:
                    decompositions[cp] = mapping

def parse_exclusions():
    print("Parsing CompositionExclusions.txt...")
    path = os.path.join(INPUT_DIR, "CompositionExclusions.txt")
    if os.path.exists(path):
        with open(path, 'r') as f:
            for line in f:
                line = line.split('#')[0].strip()
                if not line:
                    continue
                for cp in parse_codepoint_spec(line):
                    composition_exclusions.add(cp)

    # Full_Composition_Exclusion is derived from both CompositionExclusions.txt
    # and structural rules such as non-starter decompositions. Pull the derived
    # property so the composition table matches UAX #15 exactly.
    print("Parsing DerivedNormalizationProps.txt...")
    derived_path = os.path.join(INPUT_DIR, "DerivedNormalizationProps.txt")
    if os.path.exists(derived_path):
        with open(derived_path, 'r') as f:
            for raw_line in f:
                line = raw_line.split('#')[0].strip()
                if not line:
                    continue

                parts = [part.strip() for part in line.split(';')]
                if len(parts) < 2 or parts[1] != "Full_Composition_Exclusion":
                    continue

                for cp in parse_codepoint_spec(parts[0]):
                    composition_exclusions.add(cp)
    
    # Also exclude singleton decompositions
    for cp, mapping in decompositions.items():
        if len(mapping) == 1:
            composition_exclusions.add(cp)


# =============================================================================
# Range compression: merge contiguous codepoints with same value into ranges
# =============================================================================

def compress_to_ranges(entries):
    """Convert sorted (codepoint, value) list to [(start, end, value)] ranges.
    Merges contiguous codepoints with the same value."""
    if not entries:
        return []
    ranges = []
    start, val = entries[0]
    end = start
    for cp, v in entries[1:]:
        if cp == end + 1 and v == val:
            end = cp
        else:
            ranges.append((start, end, val))
            start, end, val = cp, cp, v
    ranges.append((start, end, val))
    return ranges


def compress_to_presence_ranges(codepoints):
    """Convert sorted codepoint list to [(start, end)] ranges (presence only)."""
    if not codepoints:
        return []
    ranges = []
    start = codepoints[0]
    end = start
    for cp in codepoints[1:]:
        if cp == end + 1:
            end = cp
        else:
            ranges.append((start, end))
            start = end = cp
    ranges.append((start, end))
    return ranges


# =============================================================================
# Perfect hash for composition table (two-key: first + second)
# =============================================================================

def _fnv_hash_pair(seed, first, second):
    """FNV-1a hash for a (first, second) pair."""
    h = seed
    h = ((h ^ (first & 0xFFFF)) * 0x01000193) & 0xFFFFFFFF
    h = ((h ^ (first >> 16)) * 0x01000193) & 0xFFFFFFFF
    h = ((h ^ (second & 0xFFFF)) * 0x01000193) & 0xFFFFFFFF
    h = ((h ^ (second >> 16)) * 0x01000193) & 0xFFFFFFFF
    return h


def _fnv_hash_single(seed, key):
    """FNV-1a hash for a single uint32 key."""
    h = seed
    h = ((h ^ (key & 0xFFFF)) * 0x01000193) & 0xFFFFFFFF
    h = ((h ^ (key >> 16)) * 0x01000193) & 0xFFFFFFFF
    return h


def _find_hash_params(entries, hash_fn, max_probe_limit=10):
    """Generic hash table builder using open addressing + linear probing.
    entries: list of tuples; hash_fn(seed, entry) -> int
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
                h = hash_fn(seed, entry)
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

        if best_seed is not None and best_max_probe <= max_probe_limit:
            # Rebuild with best seed
            table = [None] * table_size
            for entry in entries:
                h = hash_fn(best_seed, entry)
                slot = h % table_size
                while table[slot] is not None:
                    slot = (slot + 1) % table_size
                table[slot] = entry

            return table_size, best_seed, best_max_probe, table

    return None


def find_perfect_hash(pairs):
    """Find hash for composition pairs (first, second, composed)."""
    result = _find_hash_params(
        pairs,
        lambda seed, e: _fnv_hash_pair(seed, e[0], e[1])
    )
    if result:
        print(f"  Perfect hash: size={result[0]}, seed={result[1]}, max_probe={result[2]}")
    else:
        print("  WARNING: Could not find good hash parameters!")
    return result


def find_single_key_hash(entries, label=""):
    """Find hash for single-key entries [(key, ...), ...].
    Key is the first element of each tuple."""
    result = _find_hash_params(
        entries,
        lambda seed, e: _fnv_hash_single(seed, e[0])
    )
    if result:
        print(f"  {label} hash: size={result[0]}, seed={result[1]}, max_probe={result[2]}")
    else:
        print(f"  WARNING: {label} hash generation failed!")
    return result


def generate_c_code():
    print(f"Generating {OUTPUT_FILE}...")
    
    sorted_decomps = sorted(decompositions.items())
    sorted_compat = sorted(compat_decompositions.items())
    sorted_ccc = sorted(canonical_classes.items())
    
    # Build composition pairs
    composition_pairs = []
    for cp, mapping in decompositions.items():
        if cp in composition_exclusions: continue
        if len(mapping) == 2:
            composition_pairs.append((mapping[0], mapping[1], cp))
    composition_pairs.sort()
    
    # Build ranges
    ccc_ranges = compress_to_ranges(sorted_ccc)
    decomp_presence_ranges = compress_to_presence_ranges(sorted(decompositions.keys()))
    compat_presence_ranges = compress_to_presence_ranges(sorted(compat_decompositions.keys()))
    
    # Build composition perfect hash
    print(f"Building composition perfect hash for {len(composition_pairs)} pairs...")
    hash_result = find_perfect_hash(composition_pairs)

    # Build decomposition index tuples (cp, start_index, length)
    decomp_index = []
    di = 0
    for cp, mapping in sorted_decomps:
        decomp_index.append((cp, di, len(mapping)))
        di += len(mapping)

    print(f"Building decomp hash for {len(decomp_index)} entries...")
    decomp_hash_result = find_single_key_hash(decomp_index, label="decomp")

    # Build compat index tuples
    compat_index_tuples = []
    ci = 0
    for cp, mapping in sorted_compat:
        compat_index_tuples.append((cp, ci, len(mapping)))
        ci += len(mapping)

    print(f"Building compat hash for {len(compat_index_tuples)} entries...")
    compat_hash_result = find_single_key_hash(compat_index_tuples, label="compat")
    
    with open(OUTPUT_FILE, 'w') as f:
        f.write('/* Generated by scripts/generate_normalization_tables.py */\n')
        f.write('#include "lut_uax15_normalization.h"\n')
        f.write('#include <stddef.h>\n\n')
        
        # --- Combining Canonical Classes (original binary-search table) ---
        f.write(f'// Canonical Combining Classes ({len(sorted_ccc)} entries)\n')
        f.write('const ccc_entry_t ccc_table[] = {\n')
        for cp, ccc in sorted_ccc:
            f.write(f'    {{0x{cp:04X}, {ccc}}},\n')
        f.write('};\n\n')
        f.write(f'const size_t ccc_table_size = {len(sorted_ccc)};\n\n')
        
        # --- CCC SIMD Range Table ---
        f.write(f'// CCC Range Table ({len(ccc_ranges)} ranges, compressed from {len(sorted_ccc)} entries)\n')
        f.write('// For SIMD-accelerated range lookup. Value = CCC.\n')
        f.write('const simd_range_t ccc_ranges[] = {\n')
        for start, end, ccc in ccc_ranges:
            f.write(f'    {{0x{start:04X}, 0x{end:04X}, {ccc}}},\n')
        f.write('};\n\n')
        f.write(f'const size_t ccc_ranges_count = {len(ccc_ranges)};\n\n')

        # --- CCC Flat Array for hot range 0x0300-0x036F ---
        CCC_FLAT_START = 0x0300
        CCC_FLAT_END = 0x036F
        flat_size = CCC_FLAT_END - CCC_FLAT_START + 1
        f.write(f'// CCC Flat Array for hot range U+{CCC_FLAT_START:04X}-U+{CCC_FLAT_END:04X} ({flat_size} entries)\n')
        f.write('// Direct O(1) lookup for the most common combining marks.\n')
        f.write(f'const uint8_t ccc_flat_0300[{flat_size}] = {{\n    ')
        for i in range(flat_size):
            cp = CCC_FLAT_START + i
            ccc = canonical_classes.get(cp, 0)
            f.write(f'{ccc},')
            if (i + 1) % 16 == 0:
                f.write(f'\n    ')
        f.write('\n};\n\n')
        f.write(f'const uint32_t ccc_flat_start = 0x{CCC_FLAT_START:04X};\n')
        f.write(f'const uint32_t ccc_flat_end = 0x{CCC_FLAT_END:04X};\n\n')

        # --- Decompositions (original) ---
        decomp_data = []
        decomp_index = []
        
        current_idx = 0
        for cp, mapping in sorted_decomps:
            decomp_index.append((cp, current_idx, len(mapping)))
            decomp_data.extend(mapping)
            current_idx += len(mapping)
            
        f.write(f'// Decomposition Data Payload ({len(decomp_data)} uint32s)\n')
        f.write('const uint32_t decomp_data[] = {\n    ')
        for i, val in enumerate(decomp_data):
            f.write(f'0x{val:04X},')
            if (i+1) % 12 == 0: f.write('\n    ')
        f.write('\n};\n\n')

        f.write(f'// Canonical Decomposition Lookup ({len(decomp_index)} entries)\n')
        f.write('const decomp_index_t decomp_table[] = {\n')
        for cp, start, length in decomp_index:
            f.write(f'    {{0x{cp:04X}, {start}, {length}}},\n')
        f.write('};\n\n')
        f.write(f'const size_t decomp_table_size = {len(decomp_index)};\n\n')

        # --- Decomposition Perfect Hash Table ---
        if decomp_hash_result:
            ts, seed, mp, ht = decomp_hash_result
            f.write(f'// Decomposition Hash Table (size={ts}, seed={seed}, max_probe={mp})\n')
            f.write(f'const uint32_t decomp_hash_seed = {seed};\n')
            f.write(f'const size_t decomp_hash_size = {ts};\n')
            f.write(f'const uint32_t decomp_hash_max_probe = {mp};\n\n')
            f.write(f'const decomp_index_t decomp_hash_table[{ts}] = {{\n')
            for i, entry in enumerate(ht):
                if entry:
                    cp, si, ln = entry
                    f.write(f'    {{0x{cp:04X}, {si}, {ln}}},\n')
                else:
                    f.write(f'    {{0, 0, 0}},\n')
            f.write('};\n\n')
        else:
            f.write('const uint32_t decomp_hash_seed = 0;\n')
            f.write('const size_t decomp_hash_size = 0;\n')
            f.write('const uint32_t decomp_hash_max_probe = 0;\n\n')

        # --- Decomposition Presence Ranges ---
        f.write(f'// Canonical Decomposition Presence Ranges ({len(decomp_presence_ranges)} ranges)\n')
        f.write('// Value=1 means codepoint has canonical decomposition.\n')
        f.write('const simd_range_t decomp_ranges[] = {\n')
        for start, end in decomp_presence_ranges:
            f.write(f'    {{0x{start:04X}, 0x{end:04X}, 1}},\n')
        f.write('};\n\n')
        f.write(f'const size_t decomp_ranges_count = {len(decomp_presence_ranges)};\n\n')

        # --- Compatibility Decompositions (original) ---
        compat_data = []
        compat_index = []
        current_compat_idx = 0
        for cp, mapping in sorted_compat:
            compat_index.append((cp, current_compat_idx, len(mapping)))
            compat_data.extend(mapping)
            current_compat_idx += len(mapping)

        f.write(f'// Compatibility Decomposition Payload ({len(compat_data)} uint32s)\n')
        f.write('const uint32_t compat_data[] = {\n    ')
        for i, val in enumerate(compat_data):
            f.write(f'0x{val:04X},')
            if (i+1) % 12 == 0: f.write('\n    ')
        f.write('\n};\n\n')

        f.write(f'// Compatibility Decomposition Lookup ({len(compat_index)} entries)\n')
        f.write('const decomp_index_t compat_table[] = {\n')
        for cp, start, length in compat_index:
            f.write(f'    {{0x{cp:04X}, {start}, {length}}},\n')
        f.write('};\n\n')
        f.write(f'const size_t compat_table_size = {len(compat_index)};\n\n')

        # --- Compat Decomposition Perfect Hash Table ---
        if compat_hash_result:
            ts, seed, mp, ht = compat_hash_result
            f.write(f'// Compat Decomposition Hash Table (size={ts}, seed={seed}, max_probe={mp})\n')
            f.write(f'const uint32_t compat_hash_seed = {seed};\n')
            f.write(f'const size_t compat_hash_size = {ts};\n')
            f.write(f'const uint32_t compat_hash_max_probe = {mp};\n\n')
            f.write(f'const decomp_index_t compat_hash_table[{ts}] = {{\n')
            for i, entry in enumerate(ht):
                if entry:
                    cp, si, ln = entry
                    f.write(f'    {{0x{cp:04X}, {si}, {ln}}},\n')
                else:
                    f.write(f'    {{0, 0, 0}},\n')
            f.write('};\n\n')
        else:
            f.write('const uint32_t compat_hash_seed = 0;\n')
            f.write('const size_t compat_hash_size = 0;\n')
            f.write('const uint32_t compat_hash_max_probe = 0;\n\n')

        # --- Compat Decomposition Presence Ranges ---
        f.write(f'// Compatibility Decomposition Presence Ranges ({len(compat_presence_ranges)} ranges)\n')
        f.write('const simd_range_t compat_ranges[] = {\n')
        for start, end in compat_presence_ranges:
            f.write(f'    {{0x{start:04X}, 0x{end:04X}, 1}},\n')
        f.write('};\n\n')
        f.write(f'const size_t compat_ranges_count = {len(compat_presence_ranges)};\n\n')

        # --- Composition (original binary-search table) ---
        f.write(f'// Canonical Composition Lookup ({len(composition_pairs)} entries)\n')
        f.write('const composition_entry_t comp_table[] = {\n')
        for first, second, combined in composition_pairs:
            f.write(f'    {{0x{first:04X}, 0x{second:04X}, 0x{combined:04X}}},\n')
        f.write('};\n\n')
        f.write(f'const size_t comp_table_size = {len(composition_pairs)};\n\n')

        # --- Composition Perfect Hash Table ---
        if hash_result:
            table_size, seed, max_probe, table = hash_result
            f.write(f'// Composition Perfect Hash Table (size={table_size}, seed={seed}, max_probe={max_probe})\n')
            f.write(f'// Hash function: FNV-1a with seed, open addressing + linear probe\n')
            f.write(f'const uint32_t comp_hash_seed = {seed};\n')
            f.write(f'const size_t comp_hash_size = {table_size};\n')
            f.write(f'const uint32_t comp_hash_max_probe = {max_probe};\n\n')
            
            f.write('typedef struct { uint32_t first; uint32_t second; uint32_t composed; } comp_hash_entry_t;\n\n')
            f.write(f'const comp_hash_entry_t comp_hash_table[{table_size}] = {{\n')
            for i, entry in enumerate(table):
                if entry:
                    first, second, composed = entry
                    f.write(f'    {{0x{first:04X}, 0x{second:04X}, 0x{composed:04X}}},  // slot {i}\n')
                else:
                    f.write(f'    {{0, 0, 0}},\n')
            f.write('};\n\n')
        else:
            f.write('// Composition hash table generation failed — using binary search fallback\n')
            f.write('const uint32_t comp_hash_seed = 0;\n')
            f.write('const size_t comp_hash_size = 0;\n')
            f.write('const uint32_t comp_hash_max_probe = 0;\n\n')

    print(f"Generated {OUTPUT_FILE}")
    print(f"  CCC ranges: {len(ccc_ranges)} (from {len(sorted_ccc)} entries)")
    print(f"  Decomp presence ranges: {len(decomp_presence_ranges)}")
    print(f"  Compat presence ranges: {len(compat_presence_ranges)}")
    print(f"  Composition pairs: {len(composition_pairs)}")


def generate_h_file():
    """Generate the header file for normalization tables."""
    h_path = OUTPUT_FILE.replace('.c', '.h')
    print(f"Generating {h_path}...")
    
    h_code = """\
/**
 * @file lut_uax15_normalization.h
 * @brief UAX#15 Unicode Normalization — Data Layer
 *
 * Auto-generated by scripts/generate_normalization_tables.py
 * This header only declares DATA symbols.
 * Lookup FUNCTIONS are in src/algorithms/uax15_normalization.h
 */

#ifndef LUT_NORMALIZATION_H
#define LUT_NORMALIZATION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Check if types are already defined
#ifndef DECOMPOSITION_ENTRY_DEFINED
#define DECOMPOSITION_ENTRY_DEFINED

// Decomposition entry structure
typedef struct {
    uint32_t codepoint;
    const uint32_t *decomposed;
    size_t count;
    bool is_compatibility;
    const uint32_t *decomposition;
    size_t decomposition_len;
    uint8_t combining_class;
} decomposition_entry_t;

#endif  // DECOMPOSITION_ENTRY_DEFINED

// Basic types needed for generation
typedef struct {
    uint32_t codepoint;
    uint8_t ccc;
} ccc_entry_t;

typedef struct {
    uint32_t codepoint;
    uint32_t start_index;
    uint32_t length;
} decomp_index_t;

// Composition entry structure
typedef struct {
    uint32_t first;
    uint32_t second;
    uint32_t composed;
} composition_entry_t;

// SIMD range type (must match simd.h definition)
#ifndef SIMD_RANGE_DEFINED
#define SIMD_RANGE_DEFINED
typedef struct {
    uint32_t start;
    uint32_t end;
    uint32_t value;
} simd_range_t;
#endif

#ifndef QUICK_CHECK_RESULT_DEFINED
#define QUICK_CHECK_RESULT_DEFINED

// Quick check result enumeration
typedef enum {
    QC_YES = 0,   // Character is already normalized
    QC_NO = 1,    // Character needs normalization
    QC_MAYBE = 2  // Character might need normalization
} quick_check_result_t;

#endif  // QUICK_CHECK_RESULT_DEFINED

#ifndef NORMALIZATION_FORM_DEFINED
#define NORMALIZATION_FORM_DEFINED

// Normalization form enumeration
typedef enum {
    NFD = 0,   // Canonical Decomposition
    NFC = 1,   // Canonical Composition
    NFKD = 2,  // Compatibility Decomposition
    NFKC = 3   // Compatibility Composition
} normalization_form_t;

#endif  // NORMALIZATION_FORM_DEFINED

// =============================================================================
// Original binary-search tables (defined in lut_uax15_normalization.c)
// =============================================================================

extern const ccc_entry_t ccc_table[];
extern const size_t ccc_table_size;

extern const uint32_t decomp_data[];
extern const decomp_index_t decomp_table[];
extern const size_t decomp_table_size;

extern const uint32_t compat_data[];
extern const decomp_index_t compat_table[];
extern const size_t compat_table_size;

extern const composition_entry_t comp_table[];
extern const size_t comp_table_size;

// =============================================================================
// SIMD Range Tables (for range-based SIMD lookups)
// =============================================================================

// CCC ranges (contiguous codepoints with same CCC value)
extern const simd_range_t ccc_ranges[];
extern const size_t ccc_ranges_count;

// CCC flat array for hot range U+0300-U+036F (direct O(1) lookup)
extern const uint8_t ccc_flat_0300[];
extern const uint32_t ccc_flat_start;
extern const uint32_t ccc_flat_end;

// Canonical decomposition presence ranges (does cp have a decomposition?)
extern const simd_range_t decomp_ranges[];
extern const size_t decomp_ranges_count;

// Compatibility decomposition presence ranges
extern const simd_range_t compat_ranges[];
extern const size_t compat_ranges_count;

// =============================================================================
// Composition Perfect Hash Table (O(1) lookup)
// =============================================================================

extern const uint32_t comp_hash_seed;
extern const size_t comp_hash_size;
extern const uint32_t comp_hash_max_probe;

// =============================================================================
// Decomposition Perfect Hash Tables (O(1) lookup)
// =============================================================================

// Canonical decomposition hash
extern const uint32_t decomp_hash_seed;
extern const size_t decomp_hash_size;
extern const uint32_t decomp_hash_max_probe;
extern const decomp_index_t decomp_hash_table[];

// Compatibility decomposition hash
extern const uint32_t compat_hash_seed;
extern const size_t compat_hash_size;
extern const uint32_t compat_hash_max_probe;
extern const decomp_index_t compat_hash_table[];

// =============================================================================
// Lookup functions (defined in uax15_normalization.c)
// =============================================================================

uint8_t get_ccc(uint32_t cp);
void get_canonical_decomposition(uint32_t cp, const uint32_t **map, size_t *len);
void get_compat_decomposition(uint32_t cp, const uint32_t **map, size_t *len);
uint32_t get_composition(uint32_t first, uint32_t second);
quick_check_result_t get_quick_check(uint32_t cp, int form);

#endif  // LUT_NORMALIZATION_H
"""
    with open(h_path, 'w') as f:
        f.write(h_code)
    print(f"Generated {h_path}")


if __name__ == "__main__":
    parse_unicode_data()
    parse_exclusions()
    generate_c_code()
    generate_h_file()
