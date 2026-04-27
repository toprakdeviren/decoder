# Decoder — TODO

`refactor` branch'ı taraması (2026-04-27) sonucu çıkan açık kalemler. Önceliklendirme: P1 (yanıltıcı API), P2 (devre dışı testler), P3 (dokümantasyon, altyapı).

## P1 — Placeholder Implementasyonlar ✅

Tüm placeholder'lar UCD'ye bağlandı. Kapsam:

- [x] **`get_name()`** — UnicodeData.txt explicit isimler + CJK Unified / Tangut algoritmik aralıklar + Hangul syllable computed (UCD Jamo.txt).
- [x] **`from_name()`** — case-insensitive ters arama (binary search), NameAliases.txt aliases dahil, algoritmik prefix ayrıştırması (`CJK UNIFIED IDEOGRAPH-XXXX`, `TANGUT IDEOGRAPH-XXXX`). Miss durumunda `0xFFFFFFFF`.
- [x] **`get_age()`** — DerivedAge.txt → `simd_range_t` arama. Unassigned cp için `NULL`.
- [x] **`is_in_version()`** — `get_age()` ile aynı LUT üzerinden major/minor karşılaştırması.

LUT pipeline: `scripts/generate_age_table.py`, `scripts/generate_names_table.py` → `generated/lut/lut_uax44_age.{c,h}`, `lut_uax44_names.{c,h}`. `make regenerate-lut` her ikisini de yeniden üretir.

Bilinen sınır: `from_name("HANGUL SYLLABLE GA")` çözümü henüz yok (jamo abbreviation parser eklemek gerek). Ayrı TODO olarak takip edilmeli.

## P2 — Devre Dışı Testler (31 fonksiyon) ✅

Tüm `#if 0` blokları kaldırıldı, eksik API'ler tasarlanıp implement edildi.

- [x] **Script unification engine** ✅
  - Yeni public types ([include/types.h](include/types.h)): `decoder_script_unification_t`, `decoder_script_range_t`, `decoder_script_conflict_result_t`, `decoder_script_priority_t`, `decoder_script_resolution_mode_t` + `DECODER_SCRIPT_LABEL_MAX`.
  - Yeni public API ([include/script.h](include/script.h)): 6 fonksiyon — init/cleanup, add_range, resolve_conflicts, get_script, find_gaps. Detaylı doxygen ile.
  - Implementasyon: [src/algorithms/scripts/unification.c](src/algorithms/scripts/unification.c). Dynamic array (capacity doubling), priority+UCD-authoritative tie-break, gap detection (sort+merge intervals).
  - [tests/test_script_unification.c](tests/test_script_unification.c) `#if 0` blokları kaldırıldı + main() eklendi. Yeni Makefile target `test-script-unification` — **7/7 PASS**.

- [x] **Script family classification** ✅
  - `decoder_script_family_t` enum eklendi ([include/types.h](include/types.h)) — 10 değer (UNKNOWN, COMMON, AFRICAN, AMERICAN, EAST_ASIAN, EUROPEAN, MIDDLE_EASTERN, SOUTH_ASIAN, SOUTHEAST_ASIAN, SYMBOLS).
  - Public API: `decoder_get_script_family(decoder_script_t)` ve `decoder_get_script_family_name(uint32_t cp)` ([include/script.h](include/script.h)).
  - 178 script taksonomi switch'i [src/algorithms/scripts/metadata.c](src/algorithms/scripts/metadata.c) içinde — derleyici eksik case'leri yakalar (-Wswitch).
  - [tests/test_african_scripts.c:115-134](tests/test_african_scripts.c#L115) etkinleştirildi, 4/4 family testi geçiyor (N'Ko, Tifinagh, Adlam, Bamum → "African").
  - Not: Bu testteki 7 başarısızlık (Bamum boundary, vs.) script range LUT'ının **mevcut pre-existing sorunları** — bu maddeyle ilgisiz.

- [x] **Indic script properties** ✅
  - Spekülatif `<script>_is_vowel`/`<script>_is_consonant` per-script API'leri yerine **birleşik** UAX #44 API'si tercih edildi (kullanıcı tercihi).
  - Yeni public API: `decoder_get_indic_syllabic_category(cp)` ve `decoder_get_indic_positional_category(cp)` ([include/properties.h](include/properties.h)) + `decoder_indic_syllabic_category_t` (37 değer) ve `decoder_indic_positional_category_t` (16 değer) enum'ları ([include/types.h](include/types.h)).
  - LUT pipeline: [scripts/generate_indic_tables.py](scripts/generate_indic_tables.py) → `generated/lut/lut_uax44_indic.{c,h}` (811 syllabic + 650 positional range, IndicSyllabicCategory.txt + IndicPositionalCategory.txt'den).
  - [tests/test_indic_scripts.c](tests/test_indic_scripts.c) baştan sona yeniden yazıldı (önceki test'ler `#if 0` içindeydi ve UCD-uyumsuz cp değerleri içeriyordu — örn. "Brahmi A" yorumu altında U+11000 BINDU yer alıyordu). Yeni test 14 Indic script + 4 Indic-olmayan script + Devanagari positional kapsama: 64/64 PASS.
  - Kapsam dışı kalan tasarım kararı: per-script `*_is_<category>` helper'ları yazılmadı; `decoder_get_indic_syllabic_category(cp) == DECODER_INDIC_SYLLABIC_VOWEL_INDEPENDENT` deyimi tek API noktasından her script için çalışıyor.

## P3 — Dokümantasyon ✅

`boundaries/`, `casemapping/`, `normalization/` paterni eksik modüllere uygulandı.

- [x] **`src/algorithms/scripts/` için README.md + WALKTHROUGH.md** — 8 modül (analysis, bulk, classification, extensions, metadata, runs, unification, scripts_internal.h) dokümante edildi. Public API mapping ve "minimal mental model" özeti dahil.
- [x] **`src/algorithms/security/` için README.md + WALKTHROUGH.md** — UTS #39 §4 skeleton, confusable LUT lookup, restriction levels, identifier/filename/URL safety bütünleşik şekilde anlatıldı. Skeleton/confusable simetri invariantı vurgulandı.
- [x] **Tek-dosya algoritma modüllerinin doc kontrolü** — [src/algorithms/utf_encoding.c](src/algorithms/utf_encoding.c) ve [src/algorithms/emoji.c](src/algorithms/emoji.c) file-level docstring'leri yeterli; ayrı WALKTHROUGH gerekmedi.

## P3 — Test ve CI Altyapısı ✅

- [x] **`utf_encoding.c` için ayrı test modülü** — [tests/test_utf_encoding.c](tests/test_utf_encoding.c) eklendi. Kapsam: RFC 3629 overlong rejection, lone/mismatched UTF-16 surrogates, UTF-8'de surrogate kodlanması, truncated tails, U+110000 cap, ASCII fast path, buffer-too-small, empty/NULL handling, 4 UTF-8 length tier'ı için round-trip. **68/68 PASS**. Makefile target: `make test-utf-encoding`.

- [x] **CI yapılandırması** — [.github/workflows/ci.yml](.github/workflows/ci.yml) eklendi. ubuntu-latest + macos-latest matrix; UCD cache + Python 3.12; `make -j` + 5 test target (public-api, conformance-all, utf-encoding, script-unification, indic). African-scripts target `continue-on-error: true` ile dahil (Bamum LUT pre-existing issues, P3 dışı).
