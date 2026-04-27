#!/usr/bin/env python3
"""
Generate core Unicode property lookup tables from UCD files.

This script parses Unicode Character Database (UCD) files and generates
C lookup tables (LUT) for various Unicode properties.

Inputs:
    - UnicodeData.txt: General Category and other properties
    - PropList.txt: Binary properties
    - DerivedCoreProperties.txt: Derived core properties
    - Scripts.txt: Script assignments
    - LineBreak.txt: Line breaking properties
    - WordBreakProperty.txt: Word breaking properties
    - GraphemeBreakProperty.txt: Grapheme breaking properties
    - SentenceBreakProperty.txt: Sentence breaking properties
    - EastAsianWidth.txt: East Asian width properties

Usage:
    python3 scripts/generate_core_props.py \
        --ucd-dir data/ucd/ \
        --output-dir generated/lut/ \
        [--properties PROP1,PROP2,...]

This script generates optimized range-based lookup tables compatible with
the simd_range_t structure used throughout the codebase.
"""

import argparse
import os
import re
import sys
from collections import defaultdict
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, List, Optional, Set, Tuple


@dataclass
class Range:
    """Represents a codepoint range with a property value."""
    start: int
    end: int
    value: int  # Property value (enum or bitmask)


def parse_codepoint_range(token: str) -> Tuple[int, int]:
    """Parse a codepoint range from UCD format (e.g., '0041' or '0041..005A')."""
    token = token.strip()
    if ".." in token:
        a, b = token.split("..", 1)
        return int(a, 16), int(b, 16)
    v = int(token, 16)
    return v, v


def parse_ucd_file(
    filepath: Path,
    property_name: str,
    value_mapping: Optional[Dict[str, int]] = None,
    line_filter: Optional[callable] = None,
) -> List[Range]:
    """
    Parse a UCD file and extract property ranges.
    
    Args:
        filepath: Path to UCD file
        property_name: Name of property to extract
        value_mapping: Optional mapping from property values to enum values
        line_filter: Optional function to filter lines
    
    Returns:
        List of Range objects
    """
    if not filepath.exists():
        print(f"Warning: File not found: {filepath}", file=sys.stderr)
        return []
    
    ranges: List[Range] = []
    
    # Common UCD file pattern: CODE[..CODE] ; PROPERTY_NAME
    pattern = re.compile(
        r"^\s*([0-9A-F]{4,6}(?:\.\.[0-9A-F]{4,6})?)\s*;\s*([A-Za-z_]+)"
    )
    
    with open(filepath, 'r', encoding='utf-8') as f:
        for line in f:
            # Remove comments
            line = line.split('#', 1)[0].strip()
            if not line:
                continue
            
            # Apply line filter if provided
            if line_filter and not line_filter(line):
                continue
            
            m = pattern.match(line)
            if not m:
                continue
            
            cp_range, prop = m.groups()
            
            # Check if this is the property we're looking for
            if prop != property_name:
                continue
            
            start, end = parse_codepoint_range(cp_range)
            
            # Map property value if mapping provided
            value = 1  # Default binary property value
            if value_mapping:
                value = value_mapping.get(prop, 1)
            
            ranges.append(Range(start, end, value))
    
    return ranges


def parse_unicode_data(filepath: Path) -> Dict[int, str]:
    """
    Parse UnicodeData.txt to extract General Category for each codepoint.
    Returns a dictionary mapping codepoint to General Category.
    """
    if not filepath.exists():
        print(f"Warning: UnicodeData.txt not found: {filepath}", file=sys.stderr)
        return {}
    
    categories: Dict[int, str] = {}
    
    with open(filepath, 'r', encoding='utf-8') as f:
        for line in f:
            line = line.split('#', 1)[0].strip()
            if not line:
                continue
            
            parts = line.split(';')
            if len(parts) < 3:
                continue
            
            try:
                cp = int(parts[0], 16)
                gc = parts[2].strip()
                categories[cp] = gc
            except (ValueError, IndexError):
                continue
    
    return categories


def merge_ranges(ranges: List[Range]) -> List[Range]:
    """
    Merge overlapping and adjacent ranges with the same value.
    Returns a sorted list of non-overlapping ranges.
    """
    if not ranges:
        return []
    
    # Sort by start, then by end
    sorted_ranges = sorted(ranges, key=lambda r: (r.start, r.end))
    
    merged: List[Range] = []
    current = sorted_ranges[0]
    
    for next_range in sorted_ranges[1:]:
        # If ranges overlap or are adjacent and have same value, merge them
        if (next_range.start <= current.end + 1 and 
            next_range.value == current.value):
            current = Range(current.start, max(current.end, next_range.end), current.value)
        else:
            merged.append(current)
            current = next_range
    
    merged.append(current)
    return merged


def optimize_ranges(ranges: List[Range], max_ranges: int = 10000) -> List[Range]:
    """
    Optimize ranges by merging small adjacent ranges when possible.
    This is a simple optimization - more sophisticated algorithms could be used.
    """
    if len(ranges) <= max_ranges:
        return ranges
    
    # Group ranges by value
    by_value: Dict[int, List[Range]] = defaultdict(list)
    for r in ranges:
        by_value[r.value].append(r)
    
    # Merge ranges with same value
    optimized: List[Range] = []
    for value, value_ranges in by_value.items():
        merged = merge_ranges(value_ranges)
        optimized.extend(merged)
    
    # Sort final result
    optimized.sort(key=lambda r: (r.start, r.end))
    
    return optimized


def write_c_file(
    output_path: Path,
    ranges: List[Range],
    table_name: str,
    value_type: str = "uint32_t",
    header_include: Optional[str] = None,
) -> None:
    """Write a C file with the range table."""
    output_path.parent.mkdir(parents=True, exist_ok=True)
    
    with open(output_path, 'w', encoding='utf-8') as f:
        f.write("// Auto-generated by scripts/generate_core_props.py\n")
        f.write("// Do not edit manually.\n\n")
        
        if header_include:
            f.write(f'#include "{header_include}"\n\n')
        else:
            f.write('#include <stddef.h>\n')
            f.write('#include <stdint.h>\n')
            f.write('#include "simd.h"\n\n')
        
        f.write(f"const simd_range_t {table_name}[] = {{\n")
        for r in ranges:
            f.write(f"    {{0x{r.start:06X}, 0x{r.end:06X}, {r.value}}},\n")
        f.write("};\n\n")
        
        f.write(f"const size_t {table_name}_count = ")
        f.write(f"sizeof({table_name}) / sizeof({table_name}[0]);\n")


def generate_general_category(ucd_dir: Path, output_dir: Path) -> None:
    """Generate General Category lookup table."""
    unicode_data = ucd_dir / "UnicodeData.txt"
    
    if not unicode_data.exists():
        print(f"Warning: UnicodeData.txt not found, skipping General Category", file=sys.stderr)
        return
    
    # General Category enum mapping (simplified - should match actual enum)
    gc_mapping = {
        'Lu': 0,   # Uppercase Letter
        'Ll': 1,   # Lowercase Letter
        'Lt': 2,   # Titlecase Letter
        'Lm': 3,   # Modifier Letter
        'Lo': 4,   # Other Letter
        'Mn': 5,   # Nonspacing Mark
        'Mc': 6,   # Spacing Mark
        'Me': 7,   # Enclosing Mark
        'Nd': 8,   # Decimal Number
        'Nl': 9,   # Letter Number
        'No': 10,  # Other Number
        'Pc': 11,  # Connector Punctuation
        'Pd': 12,  # Dash Punctuation
        'Ps': 13,  # Open Punctuation
        'Pe': 14,  # Close Punctuation
        'Pi': 15,  # Initial Punctuation
        'Pf': 16,  # Final Punctuation
        'Po': 17,  # Other Punctuation
        'Sm': 18,  # Math Symbol
        'Sc': 19,  # Currency Symbol
        'Sk': 20,  # Modifier Symbol
        'So': 21,  # Other Symbol
        'Zs': 22,  # Space Separator
        'Zl': 23,  # Line Separator
        'Zp': 24,  # Paragraph Separator
        'Cc': 25,  # Control
        'Cf': 26,  # Format
        'Cs': 27,  # Surrogate
        'Co': 28,  # Private Use
        'Cn': 29,  # Unassigned
    }
    
    categories = parse_unicode_data(unicode_data)
    
    # Convert to ranges
    ranges: List[Range] = []
    current_start = None
    current_gc = None
    
    for cp in sorted(categories.keys()):
        gc = categories[cp]
        gc_value = gc_mapping.get(gc, 29)  # Default to Cn (Unassigned)
        
        if current_gc == gc_value and current_start is not None:
            # Continue current range
            continue
        else:
            # End previous range
            if current_start is not None:
                ranges.append(Range(current_start, cp - 1, gc_mapping.get(current_gc, 29)))
            
            # Start new range
            current_start = cp
            current_gc = gc
    
    # Add final range
    if current_start is not None:
        ranges.append(Range(current_start, 0x10FFFF, gc_mapping.get(current_gc, 29)))
    
    # Merge ranges
    merged = merge_ranges(ranges)
    optimized = optimize_ranges(merged)
    
    # Write output
    output_file = output_dir / "lut_general_category.c"
    write_c_file(output_file, optimized, "general_category_ranges", header_include="lut_general_category.h")
    
    # Generate header
    h_file = output_dir / "lut_general_category.h"
    h_lines = [
        "// AUTO-GENERATED FILE — DO NOT EDIT MANUALLY",
        "// Generator: scripts/generate_core_props.py",
        "",
        "#ifndef LUT_GENERAL_CATEGORY_H",
        "#define LUT_GENERAL_CATEGORY_H",
        "",
        "#include <stddef.h>",
        "#include <stdint.h>",
        '#include "simd.h"',
        "",
        "#ifdef __cplusplus",
        'extern "C" {',
        "#endif",
        "",
        "// General Category Property ranges for fast SIMD lookup",
        "extern const simd_range_t general_category_ranges[];",
        "extern const size_t general_category_ranges_count;",
        "",
        "#ifdef __cplusplus",
        "}",
        "#endif",
        "",
        "#endif /* LUT_GENERAL_CATEGORY_H */",
        "",
    ]
    with open(h_file, 'w') as f:
        f.write('\n'.join(h_lines))
    
    print(f"Generated General Category table: {len(optimized)} ranges")


def generate_binary_property(
    ucd_dir: Path,
    output_dir: Path,
    prop_file: str,
    prop_name: str,
    output_name: str,
    header_name: str,
) -> None:
    """Generate a binary property lookup table."""
    prop_path = ucd_dir / prop_file
    
    ranges = parse_ucd_file(prop_path, prop_name)
    
    if not ranges:
        print(f"Warning: No ranges found for {prop_name} in {prop_file}", file=sys.stderr)
        return
    
    merged = merge_ranges(ranges)
    optimized = optimize_ranges(merged)
    
    output_file = output_dir / f"lut_{output_name}.c"
    write_c_file(output_file, optimized, f"{output_name}_ranges", header_include=f"lut_{header_name}.h")
    
    print(f"Generated {prop_name} table: {len(optimized)} ranges")


def generate_line_break(ucd_dir: Path, output_dir: Path) -> None:
    """Generate Line Break property table."""
    generate_binary_property(
        ucd_dir, output_dir,
        "LineBreak.txt", "Line_Break",
        "uax14_linebreak", "uax14_linebreak"
    )


def generate_word_break(ucd_dir: Path, output_dir: Path) -> None:
    """Generate Word Break property table."""
    generate_binary_property(
        ucd_dir, output_dir,
        "WordBreakProperty.txt", "Word_Break",
        "uax29_wordbreak", "uax29_segmentation"
    )


def generate_grapheme_break(ucd_dir: Path, output_dir: Path) -> None:
    """Generate Grapheme Break property table."""
    generate_binary_property(
        ucd_dir, output_dir,
        "GraphemeBreakProperty.txt", "Grapheme_Cluster_Break",
        "uax29_graphemebreak", "uax29_segmentation"
    )


def generate_sentence_break(ucd_dir: Path, output_dir: Path) -> None:
    """Generate Sentence Break property table."""
    generate_binary_property(
        ucd_dir, output_dir,
        "SentenceBreakProperty.txt", "Sentence_Break",
        "uax29_sentencebreak", "uax29_segmentation"
    )


def generate_east_asian_width(ucd_dir: Path, output_dir: Path) -> None:
    """Generate East Asian Width property table."""
    generate_binary_property(
        ucd_dir, output_dir,
        "EastAsianWidth.txt", "East_Asian_Width",
        "uax11_eaw", "uax11_eaw"
    )


def generate_scripts(ucd_dir: Path, output_dir: Path) -> None:
    """Generate Script property table."""
    generate_binary_property(
        ucd_dir, output_dir,
        "Scripts.txt", "Script",
        "uax24_scripts", "uax24_scripts"
    )


def main():
    parser = argparse.ArgumentParser(
        description="Generate Unicode property lookup tables from UCD files",
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    
    parser.add_argument(
        "--ucd-dir",
        type=str,
        default="data/ucd",
        help="Directory containing UCD files (default: data/ucd)"
    )
    
    parser.add_argument(
        "--output-dir",
        type=str,
        default="generated/lut",
        help="Output directory for generated C files (default: generated/lut)"
    )
    
    parser.add_argument(
        "--properties",
        type=str,
        help="Comma-separated list of properties to generate (default: all)"
    )
    
    parser.add_argument(
        "--verbose", "-v",
        action="store_true",
        help="Verbose output"
    )
    
    args = parser.parse_args()
    
    ucd_dir = Path(args.ucd_dir)
    output_dir = Path(args.output_dir)
    
    if not ucd_dir.exists():
        print(f"Error: UCD directory not found: {ucd_dir}", file=sys.stderr)
        return 1
    
    output_dir.mkdir(parents=True, exist_ok=True)
    
    # Determine which properties to generate
    if args.properties:
        properties_to_generate = [p.strip() for p in args.properties.split(',')]
    else:
        properties_to_generate = [
            'general_category',
            'line_break',
            'word_break',
            'grapheme_break',
            'sentence_break',
            'east_asian_width',
            'scripts',
        ]
    
    if args.verbose:
        print(f"Generating properties: {', '.join(properties_to_generate)}")
        print(f"UCD directory: {ucd_dir}")
        print(f"Output directory: {output_dir}")
        print()
    
    # Generate requested properties
    generators = {
        'general_category': generate_general_category,
        'line_break': generate_line_break,
        'word_break': generate_word_break,
        'grapheme_break': generate_grapheme_break,
        'sentence_break': generate_sentence_break,
        'east_asian_width': generate_east_asian_width,
        'scripts': generate_scripts,
    }
    
    for prop in properties_to_generate:
        if prop not in generators:
            print(f"Warning: Unknown property: {prop}", file=sys.stderr)
            continue
        
        try:
            generators[prop](ucd_dir, output_dir)
        except Exception as e:
            print(f"Error generating {prop}: {e}", file=sys.stderr)
            if args.verbose:
                import traceback
                traceback.print_exc()
    
    print()
    print("Generation complete!")
    return 0


if __name__ == "__main__":
    sys.exit(main())



