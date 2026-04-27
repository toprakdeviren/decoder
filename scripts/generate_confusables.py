#!/usr/bin/env python3
"""
Generate UTS #39 confusable/skeleton LUT from Unicode confusables.txt.

Reads:  data/ucd/confusables.txt
Writes: generated/lut/lut_uts39_confusables.h
        generated/lut/lut_uts39_confusables.c

The generated tables provide:
  - confusable_entries[]: sorted by source codepoint for O(log n) binary search
  - Each entry maps source → prototype (skeleton target)
  - Multi-codepoint prototypes are stored in a flat prototype_pool[]
"""

import os
import re
import sys
from collections import defaultdict
from datetime import datetime


# =============================================================================
# FNV-1a Perfect Hash
# =============================================================================

def _fnv_hash_single(seed, key):
    h = seed
    h = ((h ^ (key & 0xFFFF)) * 0x01000193) & 0xFFFFFFFF
    h = ((h ^ (key >> 16)) * 0x01000193) & 0xFFFFFFFF
    return h


def find_single_key_hash(entries, key_fn, label=""):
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

        if best_seed is not None and best_max_probe <= 12:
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

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PROJECT_DIR = os.path.dirname(SCRIPT_DIR)
INPUT_FILE = os.path.join(PROJECT_DIR, "data", "ucd", "confusables.txt")
OUT_H = os.path.join(PROJECT_DIR, "generated", "lut", "lut_uts39_confusables.h")
OUT_C = os.path.join(PROJECT_DIR, "generated", "lut", "lut_uts39_confusables.c")


def parse_confusables(path):
    """Parse confusables.txt → list of (source_cp, target_cps, mapping_type)"""
    entries = []
    with open(path, "r", encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#"):
                continue

            # Format: SOURCE ; TARGET ; TYPE  # comment
            # TARGET can be multi-codepoint (space-separated hex values)
            match = re.match(
                r"([0-9A-Fa-f]+)\s*;\s*([0-9A-Fa-f ]+?)\s*;\s*(MA|SA|SL)\s*#",
                line,
            )
            if not match:
                # Try without comment
                match = re.match(
                    r"([0-9A-Fa-f]+)\s*;\s*([0-9A-Fa-f ]+?)\s*;\s*(MA|SA|SL)",
                    line,
                )
            if not match:
                continue

            source_hex = match.group(1)
            target_hex = match.group(2).strip()
            mapping_type = match.group(3)

            source_cp = int(source_hex, 16)
            target_cps = [int(h, 16) for h in target_hex.split()]

            entries.append((source_cp, target_cps, mapping_type))

    return entries


def build_tables(entries):
    """
    Build compact tables:
    - For single-codepoint targets: store target directly in the entry
    - For multi-codepoint targets: store offset+length into prototype_pool
    """
    # Sort by source codepoint for binary search
    entries.sort(key=lambda e: e[0])

    # Deduplicate: keep first mapping per source codepoint
    seen = set()
    deduped = []
    for source_cp, target_cps, mtype in entries:
        if source_cp not in seen:
            seen.add(source_cp)
            deduped.append((source_cp, target_cps, mtype))
    entries = deduped

    # Build prototype pool for multi-codepoint targets
    prototype_pool = []
    pool_index = {}  # tuple(target_cps) → offset

    table_entries = []
    for source_cp, target_cps, mtype in entries:
        if len(target_cps) == 1:
            # Single codepoint: store directly
            table_entries.append({
                "source": source_cp,
                "target": target_cps[0],
                "pool_offset": 0,
                "pool_length": 0,
                "mtype": mtype,
            })
        else:
            # Multi codepoint: store in pool
            key = tuple(target_cps)
            if key not in pool_index:
                pool_index[key] = len(prototype_pool)
                prototype_pool.extend(target_cps)

            offset = pool_index[key]
            table_entries.append({
                "source": source_cp,
                "target": target_cps[0],  # first codepoint for quick check
                "pool_offset": offset,
                "pool_length": len(target_cps),
                "mtype": mtype,
            })

    return table_entries, prototype_pool


def mtype_to_enum(mtype):
    """Map confusable type string to C enum value"""
    return {"MA": 0, "SA": 1, "SL": 2}.get(mtype, 0)


def write_header(path, table_entries, prototype_pool):
    with open(path, "w", encoding="utf-8") as f:
        f.write(f"""\
/**
 * Auto-generated UTS #39 Confusable Data
 * Generated: {datetime.now().strftime("%Y-%m-%d %H:%M:%S")}
 * Source: confusables.txt (Unicode 16.0.0)
 *
 * {len(table_entries)} confusable entries
 * {len(prototype_pool)} prototype pool codepoints
 *
 * DO NOT EDIT - generated by scripts/generate_confusables.py
 */

#ifndef LUT_UTS39_CONFUSABLES_H
#define LUT_UTS39_CONFUSABLES_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {{
#endif

/**
 * Confusable mapping types (from confusables.txt)
 * MA = both characters share the same skeleton (mutual)
 * SA = source → target is intentional (source is the confusable)
 * SL = source → target for a specific locale
 */
#define CONFUSABLE_TYPE_MA  0  /* Mutual/equivalent */
#define CONFUSABLE_TYPE_SA  1  /* Source → Target */
#define CONFUSABLE_TYPE_SL  2  /* Source → Target (locale) */

/**
 * Single confusable entry.
 * For single-codepoint targets, pool_length == 0 and target holds the value.
 * For multi-codepoint targets, pool_offset/pool_length index into
 * confusable_prototype_pool[].
 */
typedef struct {{
    uint32_t source;        /* Source codepoint (sorted for binary search) */
    uint32_t target;        /* Target codepoint (or first cp of multi-cp target) */
    uint16_t pool_offset;   /* Offset into prototype pool (0 if single-cp) */
    uint8_t  pool_length;   /* Length in prototype pool (0 if single-cp) */
    uint8_t  mapping_type;  /* CONFUSABLE_TYPE_MA/SA/SL */
}} confusable_entry_t;

/* Main table: sorted by source codepoint (legacy) */
extern const confusable_entry_t confusable_entries[];
extern const size_t confusable_entries_count;

/* Prototype pool for multi-codepoint targets */
extern const uint32_t confusable_prototype_pool[];
extern const size_t confusable_prototype_pool_count;

/* Perfect hash table for O(1) confusable lookup */
extern const uint32_t confusable_hash_seed;
extern const size_t confusable_hash_size;
extern const uint32_t confusable_hash_max_probe;
extern const confusable_entry_t confusable_hash_table[];

#ifdef __cplusplus
}}
#endif

#endif /* LUT_UTS39_CONFUSABLES_H */
""")


def write_source(path, table_entries, prototype_pool):
    with open(path, "w", encoding="utf-8") as f:
        f.write(f"""\
/**
 * Auto-generated UTS #39 Confusable Data
 * Generated: {datetime.now().strftime("%Y-%m-%d %H:%M:%S")}
 * Source: confusables.txt (Unicode 16.0.0)
 *
 * DO NOT EDIT - generated by scripts/generate_confusables.py
 */

#include "lut_uts39_confusables.h"

""")

        # Prototype pool
        f.write(f"/* Prototype pool: {len(prototype_pool)} codepoints */\n")
        f.write("const uint32_t confusable_prototype_pool[] = {\n")
        for i in range(0, len(prototype_pool), 12):
            chunk = prototype_pool[i : i + 12]
            line_str = ", ".join(f"0x{cp:04X}" for cp in chunk)
            f.write(f"    {line_str},\n")
        if not prototype_pool:
            f.write("    0  /* empty */\n")
        f.write("};\n")
        f.write(f"const size_t confusable_prototype_pool_count = {len(prototype_pool)};\n\n")

        # Main table
        f.write(f"/* Confusable entries: {len(table_entries)} mappings, sorted by source */\n")
        f.write("const confusable_entry_t confusable_entries[] = {\n")

        for entry in table_entries:
            src = entry["source"]
            tgt = entry["target"]
            po = entry["pool_offset"]
            pl = entry["pool_length"]
            mt = mtype_to_enum(entry["mtype"])
            f.write(f"    {{0x{src:04X}, 0x{tgt:04X}, {po}, {pl}, {mt}}},\n")

        f.write("};\n")
        f.write(f"const size_t confusable_entries_count = {len(table_entries)};\n\n")

        # --- Perfect hash table ---
        print(f"🔑 Building perfect hash for {len(table_entries)} confusable entries...")
        hash_result = find_single_key_hash(
            table_entries,
            key_fn=lambda e: e["source"],
            label="confusable"
        )

        if hash_result:
            ts, seed, mp, ht = hash_result
            f.write(f"/* Confusable Hash Table (size={ts}, seed={seed}, max_probe={mp}) */\n")
            f.write(f"const uint32_t confusable_hash_seed = {seed};\n")
            f.write(f"const size_t confusable_hash_size = {ts};\n")
            f.write(f"const uint32_t confusable_hash_max_probe = {mp};\n\n")
            f.write(f"const confusable_entry_t confusable_hash_table[{ts}] = {{\n")
            for i, entry in enumerate(ht):
                if entry:
                    src = entry["source"]
                    tgt = entry["target"]
                    po = entry["pool_offset"]
                    pl = entry["pool_length"]
                    mt = mtype_to_enum(entry["mtype"])
                    f.write(f"    {{0x{src:04X}, 0x{tgt:04X}, {po}, {pl}, {mt}}},\n")
                else:
                    f.write(f"    {{0, 0, 0, 0, 0}},\n")
            f.write("};\n")
        else:
            f.write("const uint32_t confusable_hash_seed = 0;\n")
            f.write("const size_t confusable_hash_size = 0;\n")
            f.write("const uint32_t confusable_hash_max_probe = 0;\n")


def main():
    if not os.path.exists(INPUT_FILE):
        print(f"❌ {INPUT_FILE} not found!", file=sys.stderr)
        print("   Download from: https://www.unicode.org/Public/security/16.0.0/confusables.txt")
        sys.exit(1)

    print(f"📖 Parsing {INPUT_FILE}...")
    entries = parse_confusables(INPUT_FILE)
    print(f"   Found {len(entries)} raw mappings")

    print("🔧 Building compact tables...")
    table_entries, prototype_pool = build_tables(entries)
    print(f"   {len(table_entries)} unique entries")
    print(f"   {len(prototype_pool)} prototype pool codepoints")

    # Stats
    single = sum(1 for e in table_entries if e["pool_length"] == 0)
    multi = len(table_entries) - single
    print(f"   {single} single-codepoint targets, {multi} multi-codepoint targets")

    type_counts = defaultdict(int)
    for e in table_entries:
        type_counts[e["mtype"]] += 1
    for t, c in sorted(type_counts.items()):
        print(f"   Type {t}: {c}")

    # Memory estimate
    entry_size = 4 + 4 + 2 + 1 + 1  # 12 bytes per entry
    pool_size = len(prototype_pool) * 4
    total = len(table_entries) * entry_size + pool_size
    print(f"   Memory: {total:,} bytes ({total / 1024:.1f} KB)")

    os.makedirs(os.path.dirname(OUT_H), exist_ok=True)

    print(f"📝 Writing {OUT_H}...")
    write_header(OUT_H, table_entries, prototype_pool)

    print(f"📝 Writing {OUT_C}...")
    write_source(OUT_C, table_entries, prototype_pool)

    print("✅ Done!")


if __name__ == "__main__":
    main()
