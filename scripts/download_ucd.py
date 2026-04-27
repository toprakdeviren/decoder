#!/usr/bin/env python3
"""
Download Unicode Character Database (UCD) files from unicode.org.

This script downloads the necessary UCD files for a specified Unicode version
and saves them to a local directory.

Usage:
    python3 scripts/download_ucd.py --version 17.0.0 --output data/ucd/
    python3 scripts/download_ucd.py --version 16.0.0 --output data/ucd/
    python3 scripts/download_ucd.py --version latest --output data/ucd/

Required files:
    - UnicodeData.txt: Character properties and names
    - PropList.txt: Binary properties
    - DerivedCoreProperties.txt: Derived core properties
    - Scripts.txt: Script assignments
    - Blocks.txt: Block assignments
    - LineBreak.txt: Line breaking properties
    - WordBreakProperty.txt: Word breaking properties
    - GraphemeBreakProperty.txt: Grapheme breaking properties
    - SentenceBreakProperty.txt: Sentence breaking properties
    - EastAsianWidth.txt: East Asian width properties
    - NormalizationTest.txt: Normalization test data
    - emoji/emoji-data.txt: Emoji properties
    - emoji/emoji-sequences.txt: Emoji sequences
"""

import argparse
import os
import sys
import urllib.request
import urllib.error
from pathlib import Path
from typing import List, Optional


# Base URL for Unicode UCD files
UCD_BASE_URL = "https://www.unicode.org/Public"

# Required UCD files for core functionality
REQUIRED_FILES = [
    "UnicodeData.txt",
    "PropList.txt",
    "DerivedCoreProperties.txt",
    "Scripts.txt",
    "Blocks.txt",
    "LineBreak.txt",
    "auxiliary/WordBreakProperty.txt",
    "auxiliary/GraphemeBreakProperty.txt",
    "auxiliary/SentenceBreakProperty.txt",
    "extracted/DerivedBidiClass.txt",
    "EastAsianWidth.txt",
    "NormalizationTest.txt",
]

# Emoji files (in emoji/ subdirectory)
EMOJI_FILES = [
    "emoji/emoji-data.txt",
    "emoji/emoji-sequences.txt",
    "emoji/emoji-variation-sequences.txt",
    "emoji/emoji-zwj-sequences.txt",
]

# Security-related files (different URL: /Public/security/VERSION/)
SECURITY_FILES = [
    "security/confusables.txt",
]

# Optional files for extended functionality
OPTIONAL_FILES = [
    "DerivedAge.txt",
    "DerivedGeneralCategory.txt",
    "DerivedNumericValues.txt",
    "NameAliases.txt",
    "SpecialCasing.txt",
    "CaseFolding.txt",
    "CompositionExclusions.txt",
    "DerivedNormalizationProps.txt",
    "IndicSyllabicCategory.txt",
    "IndicPositionalCategory.txt",
    "VerticalOrientation.txt",
    "BidiBrackets.txt",
    "BidiMirroring.txt",
    "BidiTest.txt",
    "IdentifierStatus.txt",
    "IdentifierType.txt",
    "Jamo.txt",
    "NamedSequences.txt",
    "StandardizedVariants.txt",
    "USourceData.txt",
    "ArabicShaping.txt",
    "HangulSyllableType.txt",
    "ScriptExtensions.txt",
    "Unihan.zip",  # Large file, optional
]


def get_latest_version() -> str:
    """Try to determine the latest Unicode version from unicode.org."""
    try:
        # Try to fetch the latest version from the Public directory
        # This is a simple approach - in practice, you might want to parse
        # the directory listing or use a more reliable method
        return "17.0.0"  # Default to latest known version
    except Exception:
        return "17.0.0"


def build_url(version: str, filename: str) -> str:
    """Build the full URL for a UCD file."""
    if filename.startswith("security/"):
        # Security files are under /Public/security/latest/
        return f"{UCD_BASE_URL}/security/latest/{filename[9:]}"
    elif filename.startswith("emoji/"):
        # Emoji files are in a subdirectory
        return f"{UCD_BASE_URL}/{version}/ucd/emoji/{filename[6:]}"
    elif filename.startswith("auxiliary/"):
        # Auxiliary files are in a subdirectory
        return f"{UCD_BASE_URL}/{version}/ucd/auxiliary/{filename[10:]}"
    elif filename.startswith("extracted/"):
        # Extracted files are in a subdirectory
        return f"{UCD_BASE_URL}/{version}/ucd/extracted/{filename[10:]}"
    else:
        return f"{UCD_BASE_URL}/{version}/ucd/{filename}"


def download_file(url: str, output_path: Path, verbose: bool = False) -> bool:
    """Download a file from URL to output path."""
    try:
        if verbose:
            print(f"Downloading: {url}")
        
        # Generate parent directory if it doesn't exist
        output_path.parent.mkdir(parents=True, exist_ok=True)
        
        # Download with progress indication - use custom headers to avoid 403
        req = urllib.request.Request(
            url,
            headers={"User-Agent": "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36"}
        )
        
        # Manual download since urlretrieve doesn't support headers easily
        with urllib.request.urlopen(req) as response, open(output_path, 'wb') as out_file:
            out_file.write(response.read())
        
        if verbose:
            print(f"  -> Saved to: {output_path}")
        return True
    except urllib.error.HTTPError as e:
        if e.code == 404:
            if verbose:
                print(f"  -> Not found (404): {url}")
            return False
        else:
            print(f"  -> HTTP Error {e.code}: {url}", file=sys.stderr)
            return False
    except urllib.error.URLError as e:
        print(f"  -> URL Error: {e.reason}", file=sys.stderr)
        return False
    except Exception as e:
        print(f"  -> Error: {e}", file=sys.stderr)
        return False


def download_ucd_files(
    version: str,
    output_dir: Path,
    files: List[str],
    verbose: bool = False,
    required: bool = True,
) -> tuple[int, int]:
    """Download a list of UCD files."""
    downloaded = 0
    failed = 0
    
    for filename in files:
        url = build_url(version, filename)
        
        # Determine output path
        if filename.startswith("security/"):
            output_path = output_dir / filename[9:]  # flatten security/ prefix
        elif filename.startswith("emoji/"):
            output_path = output_dir / "emoji" / filename[6:]
        elif filename.startswith("auxiliary/"):
            output_path = output_dir / "auxiliary" / filename[10:]
        elif filename.startswith("extracted/"):
            output_path = output_dir / "extracted" / filename[10:]
        else:
            output_path = output_dir / filename
        
        # Skip if file already exists
        if output_path.exists():
            if verbose:
                print(f"Skipping (already exists): {output_path}")
            downloaded += 1
            continue
        
        if download_file(url, output_path, verbose):
            downloaded += 1
        else:
            failed += 1
            if required:
                print(f"ERROR: Required file failed to download: {filename}", file=sys.stderr)
    
    return downloaded, failed


def main():
    parser = argparse.ArgumentParser(
        description="Download Unicode Character Database (UCD) files",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""
Examples:
  # Download Unicode 17.0.0 files
  python3 scripts/download_ucd.py --version 17.0.0 --output data/ucd/

  # Download latest version (defaults to 17.0.0)
  python3 scripts/download_ucd.py --version latest --output data/ucd/

  # Download with verbose output
  python3 scripts/download_ucd.py --version 17.0.0 --output data/ucd/ --verbose

  # Download only required files
  python3 scripts/download_ucd.py --version 17.0.0 --output data/ucd/ --required-only
        """
    )
    
    parser.add_argument(
        "--version",
        type=str,
        default="17.0.0",
        help="Unicode version to download (e.g., '17.0.0', '16.0.0', or 'latest')"
    )
    
    parser.add_argument(
        "--output",
        type=str,
        default="data/ucd",
        help="Output directory for downloaded files (default: data/ucd)"
    )
    
    parser.add_argument(
        "--verbose", "-v",
        action="store_true",
        help="Verbose output"
    )
    
    parser.add_argument(
        "--required-only",
        action="store_true",
        help="Download only required files (skip optional files)"
    )
    
    parser.add_argument(
        "--emoji-only",
        action="store_true",
        help="Download only emoji files"
    )
    
    args = parser.parse_args()
    
    # Determine version
    if args.version.lower() == "latest":
        version = get_latest_version()
        if args.verbose:
            print(f"Using latest version: {version}")
    else:
        version = args.version
    
    # Generate output directory
    output_dir = Path(args.output)
    output_dir.mkdir(parents=True, exist_ok=True)
    
    if args.verbose:
        print(f"Downloading Unicode {version} UCD files to: {output_dir}")
        print()
    
    # Download files
    total_downloaded = 0
    total_failed = 0
    
    if args.emoji_only:
        # Download only emoji files
        downloaded, failed = download_ucd_files(
            version, output_dir, EMOJI_FILES, args.verbose, required=True
        )
        total_downloaded += downloaded
        total_failed += failed
    else:
        # Download required files
        downloaded, failed = download_ucd_files(
            version, output_dir, REQUIRED_FILES, args.verbose, required=True
        )
        total_downloaded += downloaded
        total_failed += failed
        
        # Download emoji files
        downloaded, failed = download_ucd_files(
            version, output_dir, EMOJI_FILES, args.verbose, required=False
        )
        total_downloaded += downloaded
        total_failed += failed
        
        # Download security files (confusables etc.)
        downloaded, failed = download_ucd_files(
            version, output_dir, SECURITY_FILES, args.verbose, required=False
        )
        total_downloaded += downloaded
        total_failed += failed
        
        # Download optional files if requested
        if not args.required_only:
            downloaded, failed = download_ucd_files(
                version, output_dir, OPTIONAL_FILES, args.verbose, required=False
            )
            total_downloaded += downloaded
            total_failed += failed
    
    # Summary
    print()
    print(f"Download complete:")
    print(f"  Downloaded: {total_downloaded} files")
    print(f"  Failed: {total_failed} files")
    
    if total_failed > 0:
        print()
        print("WARNING: Some files failed to download. This may be normal for optional files.")
        print("Check the URLs and version number if required files failed.")
        return 1
    
    return 0


if __name__ == "__main__":
    sys.exit(main())



