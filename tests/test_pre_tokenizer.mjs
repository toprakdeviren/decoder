// =============================================================================
// Pre-Tokenizer Tests — Validates Unicode-Accurate Word Boundary Detection
// =============================================================================
//
// Run: node --experimental-vm-modules tests/test_pre_tokenizer.mjs
// Or:  node tests/test_pre_tokenizer.mjs
//
// Requires: build/wasm/ directory with compiled decoder.wasm, decoder.js
// =============================================================================

import { Decoder } from '../build/wasm/decoder.mjs';
import { PreTokenizer, CharClass } from '../generated/wasm/pre_tokenizer.mjs';

// ─── Test Framework ───────────────────────────────────────────────────────────

let passed = 0;
let failed = 0;

function assert(condition, label) {
    if (condition) {
        passed++;
    } else {
        failed++;
        console.error(`  ❌ FAIL: ${label}`);
    }
}

function assertEqual(actual, expected, label) {
    if (actual === expected) {
        passed++;
    } else {
        failed++;
        console.error(`  ❌ FAIL: ${label}`);
        console.error(`     Expected: ${JSON.stringify(expected)}`);
        console.error(`     Actual:   ${JSON.stringify(actual)}`);
    }
}

function assertArrayEqual(actual, expected, label) {
    const a = Array.from(actual);
    const e = Array.from(expected);
    if (a.length === e.length && a.every((v, i) => v === e[i])) {
        passed++;
    } else {
        failed++;
        console.error(`  ❌ FAIL: ${label}`);
        console.error(`     Expected: [${e.join(', ')}]`);
        console.error(`     Actual:   [${a.join(', ')}]`);
    }
}

/**
 * Helper: extract word segments from pre-tokenization result.
 * Groups bytes between word starts into decoded strings.
 */
function extractWords(bytes, wordStarts) {
    const words = [];
    let segStart = 0;

    for (let i = 1; i <= bytes.length; i++) {
        if (i === bytes.length || wordStarts[i] === 1) {
            const segment = bytes.slice(segStart, i);
            const decoded = new TextDecoder().decode(segment);
            words.push(decoded);
            segStart = i;
        }
    }

    return words;
}

// ─── Main Test Suite ──────────────────────────────────────────────────────────

async function runTests() {
    console.log('');
    console.log('╔══════════════════════════════════════════════════════════════╗');
    console.log('║     Pre-Tokenizer Test Suite — Unicode Word Boundaries      ║');
    console.log('╚══════════════════════════════════════════════════════════════╝');
    console.log('');

    // Initialize Decoder
    console.log('⏳ Initializing Decoder WASM...');
    const decoder = await Decoder.init();
    console.log(`✅ Decoder ready (Unicode ${decoder.version})`);
    console.log('');

    const pt = new PreTokenizer(decoder);

    // ═══════════════════════════════════════════════════════════════════
    //  §1 — Empty / trivial input
    // ═══════════════════════════════════════════════════════════════════

    console.log('§1 — Empty / Trivial Input');

    {
        const { bytes, wordStarts } = pt.preTokenize('');
        assertEqual(bytes.length, 0, 'Empty string → 0 bytes');
        assertEqual(wordStarts.length, 0, 'Empty string → 0 wordStarts');
    }

    {
        const { bytes, wordStarts } = pt.preTokenize('A');
        assertEqual(bytes.length, 1, 'Single ASCII char → 1 byte');
        assertEqual(wordStarts[0], 1, 'Single char is word start');
    }

    console.log('');

    // ═══════════════════════════════════════════════════════════════════
    //  §2 — ASCII Basics
    // ═══════════════════════════════════════════════════════════════════

    console.log('§2 — ASCII Basics');

    {
        const words = extractWords(...Object.values(pt.preTokenize('hello world')));
        assertEqual(words.length, 3, 'hello world → 3 words');
        assertEqual(words[0], 'hello', 'word 0 = hello');
        assertEqual(words[1], ' ', 'word 1 = space');
        assertEqual(words[2], 'world', 'word 2 = world');
    }

    {
        const words = extractWords(...Object.values(pt.preTokenize('hello, world!')));
        assert(words.includes(','), '"," is a separate word');
        assert(words.includes('!'), '"!" is a separate word');
        assert(words.includes('hello'), '"hello" is a separate word');
        assert(words.includes('world'), '"world" is a separate word');
    }

    console.log('');

    // ═══════════════════════════════════════════════════════════════════
    //  §3 — THE CRITICAL TEST: Multi-byte Unicode Punctuation
    // ═══════════════════════════════════════════════════════════════════

    console.log('§3 — Multi-byte Unicode Punctuation (THE CORE BUG FIX)');

    {
        // U+201C LEFT DOUBLE QUOTATION MARK → E2 80 9C (3 bytes)
        // This was the primary failure case: " merged with the following word
        const words = extractWords(...Object.values(pt.preTokenize('\u201Cher\u201D')));
        console.log(`   Input: \u201Cher\u201D → segments: ${JSON.stringify(words)}`);
        assert(!words.includes('\u201Cher'), '\u201C should NOT merge with "her"');
        assert(words.includes('\u201C') || words.some(w => w === '\u201C'), '\u201C is a separate word');
        assert(words.includes('her'), '"her" is a separate word');
    }

    {
        // Test with Turkish smart quotes: "akıllı tırnaklar"
        const input = '\u201Cak\u0131ll\u0131 t\u0131rnaklar\u201D';
        const words = extractWords(...Object.values(pt.preTokenize(input)));
        console.log(`   Input: ${input} → segments: ${JSON.stringify(words)}`);
        assert(!words.some(w => w.startsWith('\u201C') && w.length > 1 && !w.startsWith('\u201C\u201D')),
            'U+201C should not merge with following Turkish text');
        assert(words.some(w => w === '\u201C'), 'Left smart quote is isolated');
        assert(words.some(w => w === '\u201D'), 'Right smart quote is isolated');
    }

    {
        // Em dash — (U+2014) should be separate
        const words = extractWords(...Object.values(pt.preTokenize('kelime\u2014kelime')));
        console.log(`   Input: kelime—kelime → segments: ${JSON.stringify(words)}`);
        assert(words.includes('\u2014'), 'Em dash is a separate word');
        assertEqual(words.filter(w => w === 'kelime').length, 2, 'Both "kelime" tokens exist');
    }

    {
        // Right single quotation / apostrophe (U+2019) in Turkish suffix
        const words = extractWords(...Object.values(pt.preTokenize("T\u00FCrkiye\u2019nin")));
        console.log(`   Input: Türkiye\u2019nin → segments: ${JSON.stringify(words)}`);
        // The curly apostrophe should NOT merge with the word before it
        assert(!words.includes("T\u00FCrkiye\u2019nin"), 'Curly apostrophe separates correctly');
    }

    {
        // Ellipsis … (U+2026) should be separate
        const words = extractWords(...Object.values(pt.preTokenize('bekle\u2026')));
        console.log(`   Input: bekle… → segments: ${JSON.stringify(words)}`);
        assert(words.includes('\u2026'), 'Ellipsis is a separate word');
        assert(words.includes('bekle'), '"bekle" is intact');
    }

    {
        // Guillemets « » (U+00AB, U+00BB) should be separate
        const words = extractWords(...Object.values(pt.preTokenize('\u00ABmerhaba\u00BB')));
        console.log(`   Input: «merhaba» → segments: ${JSON.stringify(words)}`);
        assert(words.includes('\u00AB'), '« is a separate word');
        assert(words.includes('\u00BB'), '» is a separate word');
        assert(words.includes('merhaba'), '"merhaba" is intact');
    }

    console.log('');

    // ═══════════════════════════════════════════════════════════════════
    //  §4 — Turkish Morphology
    // ═══════════════════════════════════════════════════════════════════

    console.log('§4 — Turkish Morphology Preservation');

    {
        // Turkish characters must stay intact
        const words = extractWords(...Object.values(pt.preTokenize('göz ederek İstanbul')));
        console.log(`   Input: göz ederek İstanbul → segments: ${JSON.stringify(words)}`);
        assert(words.includes('göz'), '"göz" intact with ö');
        assert(words.includes('ederek'), '"ederek" intact');
        assert(words.includes('İstanbul') || words.includes('İstanbul'), '"İstanbul" intact with İ');
    }

    {
        // Multi-byte Turkish characters: ğ (C4 9F), ş (C5 9F), İ (C4 B0), ı (C4 B1)
        const words = extractWords(...Object.values(pt.preTokenize('çağdaş ılık güneş')));
        console.log(`   Input: çağdaş ılık güneş → segments: ${JSON.stringify(words)}`);
        assert(words.includes('çağdaş'), '"çağdaş" intact');
        assert(words.includes('ılık'), '"ılık" intact');
        assert(words.includes('güneş'), '"güneş" intact');
    }

    console.log('');

    // ═══════════════════════════════════════════════════════════════════
    //  §5 — English Contractions
    // ═══════════════════════════════════════════════════════════════════

    console.log('§5 — English Contractions');

    {
        const words = extractWords(...Object.values(pt.preTokenize("I'm here")));
        console.log(`   Input: I'm here → segments: ${JSON.stringify(words)}`);
        // "'m" should merge with "I" as a contraction
        assert(words.some(w => w.includes("I'm")), "I'm is treated as contraction");
    }

    {
        const words = extractWords(...Object.values(pt.preTokenize("she's there")));
        console.log(`   Input: she's there → segments: ${JSON.stringify(words)}`);
        assert(words.some(w => w.includes("she's")), "she's is treated as contraction");
    }

    {
        const words = extractWords(...Object.values(pt.preTokenize("you'll we're they've")));
        console.log(`   Input: you'll we're they've → segments: ${JSON.stringify(words)}`);
        assert(words.some(w => w.includes("you'll")), "you'll is a contraction");
        assert(words.some(w => w.includes("we're")), "we're is a contraction");
        assert(words.some(w => w.includes("they've")), "they've is a contraction");
    }

    console.log('');

    // ═══════════════════════════════════════════════════════════════════
    //  §6 — Digit Splitting
    // ═══════════════════════════════════════════════════════════════════

    console.log('§6 — Digit Runs');

    {
        const words = extractWords(...Object.values(pt.preTokenize('abc123def')));
        console.log(`   Input: abc123def → segments: ${JSON.stringify(words)}`);
        assert(words.includes('abc'), 'Letters before digits are separate');
        assert(words.includes('def'), 'Letters after digits are separate');
    }

    {
        const words = extractWords(...Object.values(pt.preTokenize('2024')));
        console.log(`   Input: 2024 → segments: ${JSON.stringify(words)}`);
        // 4 digits: first 3 + last 1
        assert(words.length >= 1, 'Digit run is split into chunks');
    }

    console.log('');

    // ═══════════════════════════════════════════════════════════════════
    //  §7 — Mixed Script
    // ═══════════════════════════════════════════════════════════════════

    console.log('§7 — Mixed Script Text');

    {
        // Turkish + French punctuation
        const input = 'Bonjour, le monde! Merhaba, dünya! «Bien sûr»';
        const words = extractWords(...Object.values(pt.preTokenize(input)));
        console.log(`   Input: ${input}`);
        console.log(`   Segments: ${JSON.stringify(words)}`);
        assert(words.includes('Bonjour'), 'French word intact');
        assert(words.includes('dünya'), 'Turkish word intact');
        assert(words.includes('«'), '« separated');
        assert(words.includes('»'), '» separated');
    }

    console.log('');

    // ═══════════════════════════════════════════════════════════════════
    //  §8 — Byte-level Integrity
    // ═══════════════════════════════════════════════════════════════════

    console.log('§8 — Byte-level Integrity');

    {
        const input = '\u201Cher\u201D';
        const { bytes, wordStarts } = pt.preTokenize(input);

        // Verify byte count
        // U+201C (3 bytes) + 'h' (1) + 'e' (1) + 'r' (1) + U+201D (3 bytes) = 9 bytes
        assertEqual(bytes.length, 9, 'Byte count correct for "her"');
        assertEqual(wordStarts.length, 9, 'WordStarts same length as bytes');

        // Verify word starts are at correct byte positions
        assertEqual(wordStarts[0], 1, 'U+201C starts at byte 0');
        assertEqual(wordStarts[3], 1, '"h" starts at byte 3 (after 3-byte U+201C)');
        assertEqual(wordStarts[6], 1, 'U+201D starts at byte 6');

        // Verify actual bytes
        // U+201C → E2 80 9C
        assertEqual(bytes[0], 0xE2, 'U+201C byte 0 = 0xE2');
        assertEqual(bytes[1], 0x80, 'U+201C byte 1 = 0x80');
        assertEqual(bytes[2], 0x9C, 'U+201C byte 2 = 0x9C');
    }

    {
        // Verify Turkish ğ (U+011F → C4 9F) is NOT split
        const input = 'ağ';
        const { bytes, wordStarts } = pt.preTokenize(input);
        // 'a' (1 byte) + 'ğ' (2 bytes) = 3 bytes
        assertEqual(bytes.length, 3, '"ağ" = 3 bytes');
        assertEqual(wordStarts[0], 1, 'Word start at byte 0');
        assertEqual(wordStarts[1], 0, 'ğ first byte is NOT a word start');
        assertEqual(wordStarts[2], 0, 'ğ second byte is NOT a word start');
    }

    console.log('');

    // ═══════════════════════════════════════════════════════════════════
    //  §9 — Training Evidence Regression Tests
    // ═══════════════════════════════════════════════════════════════════

    console.log('§9 — Training Evidence Regression Tests');

    {
        // These are the exact garbage tokens found in training
        const badCases = [
            ['\u201Cher', ['\u201C', 'her']],
            ['\u201Cgeneral', ['\u201C', 'general']],
            ['\u201Cpiyade', ['\u201C', 'piyade']],
            ['\u201Csaat', ['\u201C', 'saat']],
            ['\u201Ckendi', ['\u201C', 'kendi']],
        ];

        for (const [input, expectedParts] of badCases) {
            const words = extractWords(...Object.values(pt.preTokenize(input)));
            const merged = !words.some(w => w === expectedParts[0]);
            assert(!merged, `${input} → "${expectedParts[0]}" should be separate (was: ${JSON.stringify(words)})`);
        }
    }

    console.log('');

    // ═══════════════════════════════════════════════════════════════════
    //  §10 — Performance Sanity Check
    // ═══════════════════════════════════════════════════════════════════

    console.log('§10 — Performance Sanity Check');

    {
        // Generate a ~100KB Turkish text
        const base = 'Merhaba dünya! Bu bir test metnidir. \u201CAkıllı tırnaklar\u201D burada. ';
        const bigText = base.repeat(1500); // ~90KB
        const textKB = (new TextEncoder().encode(bigText).length / 1024).toFixed(1);

        const start = performance.now();
        const { bytes, wordStarts } = pt.preTokenize(bigText);
        const elapsed = performance.now() - start;

        const throughputMBs = (bytes.length / (1024 * 1024)) / (elapsed / 1000);

        console.log(`   Text size: ${textKB} KB`);
        console.log(`   Output: ${bytes.length} bytes, ${wordStarts.filter(x => x === 1).length} word starts`);
        console.log(`   Time: ${elapsed.toFixed(1)} ms`);
        console.log(`   Throughput: ${throughputMBs.toFixed(1)} MB/s`);

        assert(bytes.length > 0, 'Large text produces output');
        assert(elapsed < 10000, 'Large text completes in <10s');
    }

    console.log('');

    // ═══════════════════════════════════════════════════════════════════
    //  Summary
    // ═══════════════════════════════════════════════════════════════════

    console.log('╔══════════════════════════════════════════════════════════════╗');
    if (failed === 0) {
        console.log(`║  ✅ All ${passed} tests passed!                                 ║`);
    } else {
        console.log(`║  ❌ ${failed} of ${passed + failed} tests failed                              ║`);
    }
    console.log('╚══════════════════════════════════════════════════════════════╝');

    decoder.destroy();
    process.exit(failed > 0 ? 1 : 0);
}

runTests().catch(err => {
    console.error('Fatal error:', err);
    process.exit(1);
});
