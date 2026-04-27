# =============================================================================
# Unicode Library Makefile
# Optimized build system for the Unicode library
# =============================================================================

# Compiler and flags
CC = gcc

# Architecture flags. Default targets the build host (-march=native) for
# development speed. Override for portable distribution builds, e.g.:
#   make ARCH_FLAGS="-march=x86-64-v2 -mtune=generic"
#   make ARCH_FLAGS=                                  # no architecture tuning
# On ARM64 the default is the portable armv8-a baseline with NEON.
ifeq ($(shell uname -m),arm64)
    ARCH_FLAGS ?= -march=armv8-a+simd
else
    ARCH_FLAGS ?= -march=native -mtune=native
endif

CFLAGS = -Wall -Wextra -std=c11 -O3 -fPIC $(ARCH_FLAGS) -Wno-missing-field-initializers -D_GNU_SOURCE
DEBUG_CFLAGS = -Wall -Wextra -std=c11 -g -O0 -fPIC -DDEBUG -Wno-missing-field-initializers -D_GNU_SOURCE
RELEASE_CFLAGS = -Wall -Wextra -std=c11 -O3 -fPIC $(ARCH_FLAGS) -DNDEBUG -Wno-missing-field-initializers -D_GNU_SOURCE

# Verbose mode (default: quiet)
ifeq ($(VERBOSE),1)
    Q =
    ECHO = @echo
    PROGRESS = @echo
else
    Q = @
    ECHO = @echo
    PROGRESS = @echo
endif

# Unicode version — single source of truth
UNICODE_VERSION = 17.0.0

# Directories
SRC_DIR = src
BUILD_DIR = build
INCLUDE_DIR = include
TESTS_DIR = tests
SCRIPTS_DIR = scripts
UCD_DIR = data/ucd
LUT_DIR = generated/lut

# Find all C source files (hand-written in src/ + auto-generated in generated/lut/)
SRC_SOURCES = $(shell find src -name "*.c" ! -path "*/async_streaming/*" ! -name "*_demo.c" ! -name "*_example.c")
LUT_SOURCES = $(wildcard generated/lut/*.c)
SOURCES = $(SRC_SOURCES) $(LUT_SOURCES)

# Modüler header dosyaları için include path
INCLUDES = -Iinclude -Iinclude/decoder -Isrc -Isrc/api -Isrc/core -Isrc/platform -Isrc/internal -Isrc/algorithms -Isrc/utils -Igenerated/lut -Igenerated/enums

# Object files (from both src/ and generated/)
SRC_OBJECTS = $(SRC_SOURCES:$(SRC_DIR)/%.c=$(BUILD_DIR)/%.o)
LUT_OBJECTS = $(LUT_SOURCES:generated/%.c=$(BUILD_DIR)/generated/%.o)
OBJECTS = $(SRC_OBJECTS) $(LUT_OBJECTS)

# Progress tracking
TOTAL_FILES = $(words $(SOURCES))

# Library targets
STATIC_LIB = $(BUILD_DIR)/libunicode.a
SHARED_LIB = $(BUILD_DIR)/libunicode.so

# Normalization throughput benchmark around public UTF-8 APIs
BENCH_NORMALIZE_EXE = $(BUILD_DIR)/bench_normalize
# Comprehensive public UTF-8 API benchmark (case, segmentation, properties)
BENCH_UTF8_API_EXE = $(BUILD_DIR)/bench_utf8_api
# UTF-32 boundary bulk-vs-scalar benchmark
BENCH_BOUNDARIES_EXE = $(BUILD_DIR)/bench_boundaries
# MuPDF + Decoder PDF extraction pipeline benchmark
BENCH_PDF_EXE = $(BUILD_DIR)/bench_pdf_pipeline
BENCH_INPUTS ?=
BENCH_PDF_INPUT ?= benchmark/pdf

# MuPDF configuration (Homebrew)
MUPDF_PREFIX = $(shell brew --prefix mupdf 2>/dev/null)
MUPDF_CFLAGS = -I$(MUPDF_PREFIX)/include
MUPDF_LDFLAGS = -L$(MUPDF_PREFIX)/lib -lmupdf -lmupdf-third

# PDF Normalize tool
PDF_NORMALIZE_EXE = $(BUILD_DIR)/pdf_normalize

# Default target: ensure generated data exists, then build in sub-make
# (sub-make is needed because SOURCES uses $(shell find ...) which
#  evaluates at parse time — before ensure-lut has run)
all:
	@$(MAKE) --no-print-directory ensure-lut
	@$(MAKE) --no-print-directory $(STATIC_LIB)

# Alias: build static library only
lib: $(STATIC_LIB)

# Shared library (.so)
shared: $(SHARED_LIB)

# Static library
$(STATIC_LIB): $(OBJECTS)
	$(ECHO) "🔧 Building Unicode static library: $(STATIC_LIB)"
	$(Q)mkdir -p $(BUILD_DIR)
	$(Q)rm -f $@
	$(Q)ar rcs $@ $(OBJECTS)
	$(ECHO) "✅ Unicode static library built successfully"


# Shared library
$(SHARED_LIB): $(OBJECTS)
	$(ECHO) "🔧 Building Unicode shared library: $(SHARED_LIB)"
	$(Q)mkdir -p $(BUILD_DIR)
	$(Q)$(CC) -shared -fPIC -o $@ $^
	$(ECHO) "✅ Unicode shared library built successfully"


# Compile object files (from src/)
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c
	$(Q)mkdir -p $(dir $@)
	$(PROGRESS) "🔨 Compiling $(notdir $<)..."
	$(Q)$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@

# Compile object files (from generated/)
$(BUILD_DIR)/generated/%.o: generated/%.c
	$(Q)mkdir -p $(dir $@)
	$(PROGRESS) "🔨 Compiling $(notdir $<)..."
	$(Q)$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@

# Clean
clean:
	@echo "🧹 Cleaning build files..."
	rm -rf $(BUILD_DIR)
	@echo "✅ Clean completed"

# Code coverage analysis
coverage: CFLAGS += --coverage
coverage: test-all
	@echo "📊 Generating code coverage report..."
	@mkdir -p coverage
	@echo "Coverage analysis completed. Use 'gcov' or 'lcov' for detailed reports."

# Static analysis with cppcheck
lint:
	@echo "🔍 Running static analysis..."
	@if command -v cppcheck >/dev/null 2>&1; then \
		cppcheck --enable=all --inconclusive --std=c11 \
			--suppress=missingIncludeSystem \
			--suppress=unusedFunction \
			--suppress=unmatchedSuppression \
			src/ include/ tests/ tools/; \
	else \
		echo "⚠️  cppcheck not found. Install with: brew install cppcheck"; \
	fi

compile-commands:
	@echo "🧾 Regenerating compile_commands.json..."
	@if command -v bear >/dev/null 2>&1; then \
		rm -f compile_commands.json; \
		bear --output compile_commands.json -- $(MAKE) --no-print-directory clean all; \
		echo "✅ compile_commands.json updated"; \
	else \
		echo "⚠️  bear not found. Install with: brew install bear"; \
	fi

inspect:
	@TARGET_PATH="$(DIR)"; \
	if [ -z "$$TARGET_PATH" ]; then TARGET_PATH="src"; fi; \
	INSPECT_FORMAT="$(FORMAT)" INSPECT_SEVERITIES="$(SEVERITIES)" INSPECT_VIEW="$(VIEW)" \
	./scripts/inspect_path.sh "$$TARGET_PATH" "$(OUTPUT)"

inspect-json:
	@TARGET_PATH="$(DIR)"; \
	if [ -z "$$TARGET_PATH" ]; then TARGET_PATH="src"; fi; \
	INSPECT_FORMAT=json INSPECT_SEVERITIES="$(SEVERITIES)" INSPECT_VIEW=report \
	./scripts/inspect_path.sh "$$TARGET_PATH" "$(OUTPUT)"

inspect-sarif:
	@TARGET_PATH="$(DIR)"; \
	if [ -z "$$TARGET_PATH" ]; then TARGET_PATH="src"; fi; \
	INSPECT_FORMAT=sarif INSPECT_SEVERITIES="$(SEVERITIES)" INSPECT_VIEW=report \
	./scripts/inspect_path.sh "$$TARGET_PATH" "$(OUTPUT)"

inspect-fixlist:
	@TARGET_PATH="$(DIR)"; \
	if [ -z "$$TARGET_PATH" ]; then TARGET_PATH="src"; fi; \
	INSPECT_FORMAT=text INSPECT_SEVERITIES="$(SEVERITIES)" INSPECT_VIEW=fixlist \
	./scripts/inspect_path.sh "$$TARGET_PATH" "$(OUTPUT)"

inspect-open:
	@TARGET_PATH="$(DIR)"; \
	if [ -z "$$TARGET_PATH" ]; then TARGET_PATH="src"; fi; \
	INSPECT_FORMAT="$(FORMAT)" INSPECT_SEVERITIES="$(SEVERITIES)" INSPECT_VIEW="$(VIEW)" \
	INSPECT_OPEN=1 INSPECT_PAGER="$(PAGER_CMD)" \
	./scripts/inspect_path.sh "$$TARGET_PATH" "$(OUTPUT)"

# Code formatting with clang-format
format:
	@echo "🎨 Formatting code..."
	@if command -v clang-format >/dev/null 2>&1; then \
		find src/ include/ tests/ tools/ -name "*.c" -o -name "*.h" | \
		xargs clang-format -i -style="{BasedOnStyle: Google, IndentWidth: 4, ColumnLimit: 100}"; \
		echo "✅ Code formatting completed"; \
	else \
		echo "⚠️  clang-format not found. Install with: brew install clang-format"; \
	fi

# Generate documentation with doxygen (requires Doxyfile in repo root)
docs:
	@echo "📚 Generating documentation..."
	@if command -v doxygen >/dev/null 2>&1; then \
		doxygen Doxyfile; \
		echo "✅ Documentation generated in docs/html/"; \
	else \
		echo "⚠️  doxygen not found. Install with: brew install doxygen"; \
	fi

# Comprehensive check: lint + test + coverage
check: lint test-all coverage
	@echo "✅ Comprehensive check completed"

# Install development dependencies (macOS)
install-deps:
	@echo "📦 Installing development dependencies..."
	@if command -v brew >/dev/null 2>&1; then \
		brew install cppcheck clang-format doxygen lcov bear jq; \
		echo "✅ Development dependencies installed"; \
	else \
		echo "⚠️  Homebrew not found. Please install dependencies manually:"; \
		echo "   - cppcheck (static analysis)"; \
		echo "   - clang-format (code formatting)"; \
		echo "   - doxygen (documentation)"; \
		echo "   - lcov (coverage reporting)"; \
		echo "   - bear (compile_commands.json generation)"; \
		echo "   - jq (report transforms)"; \
	fi

# Help target
help:
	@echo "🚀 Unicode Library Build System"
	@echo "================================"
	@echo ""
	@echo "Library:"
	@echo "  all          - Download UCD if needed, generate LUTs, build libunicode.a"
	@echo "  lib          - Same as static library output (see all)"
	@echo "  shared       - Build shared library (libunicode.so)"
	@echo "  clean        - Remove build/"
	@echo "  clean-data   - Remove data/ucd and generated/lut (regenerate with make)"
	@echo ""
	@echo "Tests:"
	@echo "  test-all     - Run main unit test suite"
	@echo "  test-framework - Verify failed assertions fail the suite"
	@echo "  test-utf8-case - UTF-8 case conversion tests"
	@echo "  test-conformance-all - UAX #15 + UAX #29 segment tests"
	@echo "  benchmark    - Run public UTF-8 normalization benchmark (built-ins by default)"
	@echo "  bench-api    - Run public UTF-8 API benchmark"
	@echo "  benchmark-boundaries - Run UTF-32 boundary bulk-vs-scalar benchmark"
	@echo "  benchmark-pdf - Run MuPDF + Decoder PDF pipeline benchmark"
	@echo "  benchmark-all - Correctness suite + public UTF-8 normalization throughput"
	@echo ""
	@echo "Tools (see tools/README.md):"
	@echo "  all-tools    - pdf_normalize, text_normalize, pdf_ocr"
	@echo "  install      - Install lib + headers + tools/decoder CLI to /usr/local"
	@echo ""
	@echo "Quality:"
	@echo "  lint         - cppcheck on src/, include/, tests/, tools/"
	@echo "  inspect      - cppcheck on DIR=<path> (FORMAT=text|json|sarif, VIEW=report|fixlist)"
	@echo "  inspect-open - inspect then open report with bat/less/cat"
	@echo "  inspect-json - JSON report for DIR=<path>"
	@echo "  inspect-sarif - SARIF report for DIR=<path>"
	@echo "  inspect-fixlist - grouped text summary for DIR=<path>"
	@echo "  compile-commands - refresh compile_commands.json with Bear"
	@echo "  format       - clang-format"
	@echo "  docs         - Doxygen (requires Doxyfile)"
	@echo "  coverage     - test-all with coverage flags"
	@echo "  check        - lint + test-all + coverage"
	@echo ""
	@echo "Data pipeline:"
	@echo "  download-ucd    - UCD $(UNICODE_VERSION)"
	@echo "  regenerate-lut  - Full LUT rebuild from UCD"
	@echo "  generate-*        - Individual table generators (see Makefile)"
	@echo ""
	@echo "Other:"
	@echo "  wasm         - Emscripten build (requires emcc + generated/wasm glue)"
	@echo "  install-deps - Homebrew dev tools (cppcheck, clang-format, doxygen, lcov)"

# Install: library headers + all CLI tools as 'decoder' system-wide
install: all-tools
	@echo "📦 Installing Decoder library + tools..."
	@mkdir -p /usr/local/lib
	@mkdir -p /usr/local/include
	@mkdir -p /usr/local/include/decoder
	@mkdir -p /usr/local/bin
	cp $(STATIC_LIB) /usr/local/lib/
	cp $(INCLUDE_DIR)/*.h /usr/local/include/decoder/
	@# Install internal tool binaries (used by decoder script)
	cp $(BUILD_DIR)/pdf_normalize  /usr/local/bin/pdf_normalize
	cp $(BUILD_DIR)/text_normalize /usr/local/bin/text_normalize
	@if [ -x "$(BUILD_DIR)/pdf_ocr" ]; then \
		cp $(BUILD_DIR)/pdf_ocr /usr/local/bin/pdf_ocr; \
	fi
	@# Install the unified 'decoder' CLI
	cp tools/decoder /usr/local/bin/decoder
	chmod +x /usr/local/bin/decoder
	@echo ""
	@echo "✅ Installed to /usr/local/bin/decoder"
	@echo "   decoder pdf --help"
	@echo "   decoder normalize --help"

# Uninstall
uninstall:
	@echo "🗑️  Uninstalling Decoder library + tools..."
	rm -f /usr/local/lib/libunicode.a
	rm -rf /usr/local/include/decoder
	rm -f /usr/local/bin/decoder
	rm -f /usr/local/bin/pdf_normalize
	rm -f /usr/local/bin/text_normalize
	rm -f /usr/local/bin/pdf_ocr
	@echo "✅ Uninstallation completed"

# Generate UTS #51 Emoji LUT
generate-emoji-lut:
	@echo "🔄 Generating UTS #51 Emoji LUT..."
	@python3 scripts/generate_emoji_tables.py
	@echo "✅ Emoji LUT generated"

# Generate UAX #24 Script Tables from Scripts.txt
generate-script-tables:
	@echo "🔄 Generating UAX #24 Script Tables..."
	@python3 scripts/generate_scripts_lut.py
	@echo "✅ Script tables generated"

# Generate UAX #29/14 Boundary Tables
generate-boundary-tables:
	@echo "🔄 Generating UAX #29/14 Boundary Tables..."
	@python3 scripts/generate_boundary_tables.py code
	@echo "✅ Boundary tables generated"

# Generate UAX #24 Block Tables
generate-block-tables:
	@echo "🔄 Generating UAX #24 Block Tables..."
	@python3 scripts/generate_block_lut.py --blocks data/ucd/Blocks.txt --out-c generated/lut/lut_uax24_blocks.c --out-h generated/lut/lut_uax24_blocks.h
	@echo "✅ Block tables generated"

# Generate UAX #44 Character Database Tables
generate-chardb-tables:
	@echo "🔄 Generating UAX #44 Character Database Tables..."
	@python3 scripts/generate_chardb_tables.py
	@echo "✅ Character database tables generated"

# Generate UAX #44 Age Tables (DerivedAge.txt)
generate-age-tables:
	@echo "🔄 Generating UAX #44 Age Tables..."
	@python3 scripts/generate_age_table.py
	@echo "✅ Age tables generated"

# Generate UAX #44 Name Tables (UnicodeData.txt + NameAliases.txt)
generate-names-tables:
	@echo "🔄 Generating UAX #44 Name Tables..."
	@python3 scripts/generate_names_table.py
	@echo "✅ Name tables generated"

# Generate UAX #44 Indic Tables (IndicSyllabicCategory + IndicPositionalCategory)
generate-indic-tables:
	@echo "🔄 Generating UAX #44 Indic Tables..."
	@python3 scripts/generate_indic_tables.py
	@echo "✅ Indic tables generated"

# Generate General Category Tables
generate-general-category:
	@echo "🔄 Generating General Category Tables..."
	@python3 scripts/generate_core_props.py --ucd-dir data/ucd --output-dir generated/lut --properties general_category
	@echo "✅ General category tables generated"

# Generate UAX #15 Normalization Tables
generate-normalization-tables:
	@echo "🔄 Generating UAX #15 Normalization Tables..."
	@python3 scripts/generate_normalization_tables.py
	@echo "✅ Normalization tables generated"

# =============================================================================
# UCD Download & LUT Generation Pipeline
# Both data/ucd/ and generated/lut/ are auto-generated — NOT committed to git.
# Running `make` transparently handles download + codegen if needed.
# =============================================================================

# Download UCD files from unicode.org (idempotent — skips if already present)
download-ucd:
	@echo "📥 Downloading Unicode $(UNICODE_VERSION) UCD files..."
	@python3 $(SCRIPTS_DIR)/download_ucd.py --version $(UNICODE_VERSION) --output $(UCD_DIR)
	@echo "✅ UCD files ready"

# Silent check: ensure UCD is present, download if not
ensure-ucd:
	@if [ ! -f $(UCD_DIR)/UnicodeData.txt ]; then \
		echo "📥 UCD not found — downloading Unicode $(UNICODE_VERSION)..."; \
		python3 $(SCRIPTS_DIR)/download_ucd.py --version $(UNICODE_VERSION) --output $(UCD_DIR); \
		echo "✅ UCD downloaded"; \
	fi

# Silent check: ensure LUT tables are generated, codegen if not
ensure-lut: ensure-ucd
	@if [ ! -f $(LUT_DIR)/lut_normalization.c ]; then \
		echo "⚙️  LUT tables not found — generating from UCD..."; \
		$(MAKE) regenerate-lut; \
	fi

# Regenerate entire LUT directory from scratch
# This proves that generated/lut/ is 100% auto-generated
regenerate-lut: ensure-ucd
	@echo "🗑️  Wiping $(LUT_DIR)/..."
	@rm -rf $(LUT_DIR)
	@mkdir -p $(LUT_DIR)
	@echo "🔄 Regenerating all LUT data from UCD sources..."
	@$(MAKE) generate-block-tables
	@$(MAKE) generate-boundary-tables
	@$(MAKE) generate-case-tables
	@$(MAKE) generate-chardb-tables
	@$(MAKE) generate-age-tables
	@$(MAKE) generate-names-tables
	@$(MAKE) generate-indic-tables
	@$(MAKE) generate-confusables
	@$(MAKE) generate-emoji-lut
	@$(MAKE) generate-general-category
	@$(MAKE) generate-normalization-tables
	@$(MAKE) generate-script-tables
	@echo "✅ All LUT data regenerated from scratch!"

# Full clean including generated data (UCD + LUT)
clean-data:
	@echo "🗑️  Removing generated data..."
	@rm -rf $(UCD_DIR)
	@rm -rf $(LUT_DIR)
	@echo "✅ Generated data removed"

# Generate case mapping tables from UCD
generate-case-tables:
	@echo "🔄 Generating case mapping tables..."
	@python3 scripts/generate_case_tables.py
	@echo "✅ Case mapping tables generated"

# Generate UTS #39 confusable tables from UCD
generate-confusables:
	@echo "🔄 Generating confusable tables..."
	@python3 scripts/generate_confusables.py
	@echo "✅ Confusable tables generated"

# Show build info
info:
	@echo "📋 Unicode Library Build Info:"
	@echo "  Compiler: $(CC)"
	@echo "  Flags: $(CFLAGS)"
	@echo "  Sources: $(words $(SOURCES)) files"
	@echo "  Objects: $(words $(OBJECTS)) files"
	@echo "  Static lib: $(STATIC_LIB)"
	@echo "  Shared lib: $(SHARED_LIB)"

# Build + run normalization throughput benchmark on stable corpora or BENCH_INPUTS
benchmark: $(BENCH_NORMALIZE_EXE)
	@echo "🏃 Running bench_normalize on public UTF-8 APIs..."
	@$(BENCH_NORMALIZE_EXE) $(BENCH_INPUTS)

# Build + run comprehensive public UTF-8 API benchmark
bench-api: $(BENCH_UTF8_API_EXE)
	@echo "🏃 Running bench_utf8_api on public UTF-8 APIs..."
	@$(BENCH_UTF8_API_EXE) $(BENCH_INPUTS)

# Build + run boundary benchmark on UTF-32 segmentation APIs
benchmark-boundaries: $(BENCH_BOUNDARIES_EXE)
	@echo "🏃 Running bench_boundaries on UTF-32 boundary APIs..."
	@$(BENCH_BOUNDARIES_EXE) $(BENCH_INPUTS)

# Build + run MuPDF + Decoder PDF pipeline benchmark
benchmark-pdf: $(BENCH_PDF_EXE)
	@echo "🏃 Running bench_pdf_pipeline on $(BENCH_PDF_INPUT)..."
	@$(BENCH_PDF_EXE) $(BENCH_PDF_INPUT)

$(BENCH_NORMALIZE_EXE): tests/bench_normalize.c $(STATIC_LIB)
	@echo "🔧 Building bench_normalize..."
	@mkdir -p $(BUILD_DIR)
	$(CC) $(RELEASE_CFLAGS) $(INCLUDES) -o $@ $< $(STATIC_LIB) -lm
	@echo "✅ bench_normalize built"

$(BENCH_UTF8_API_EXE): tests/bench_utf8_api.c $(STATIC_LIB)
	@echo "🔧 Building bench_utf8_api..."
	@mkdir -p $(BUILD_DIR)
	$(CC) $(RELEASE_CFLAGS) $(INCLUDES) -o $@ $< $(STATIC_LIB) -lm
	@echo "✅ bench_utf8_api built"

$(BENCH_BOUNDARIES_EXE): tests/bench_boundaries.c $(STATIC_LIB)
	@echo "🔧 Building bench_boundaries..."
	@mkdir -p $(BUILD_DIR)
	$(CC) $(RELEASE_CFLAGS) $(INCLUDES) -o $@ $< $(STATIC_LIB) -lm
	@echo "✅ bench_boundaries built"

$(BENCH_PDF_EXE): tests/bench_pdf_pipeline.c $(STATIC_LIB)
	@echo "🔧 Building bench_pdf_pipeline..."
	@mkdir -p $(BUILD_DIR)
	$(CC) $(RELEASE_CFLAGS) $(INCLUDES) $(MUPDF_CFLAGS) -o $@ $< $(STATIC_LIB) $(MUPDF_LDFLAGS) -lm
	@echo "✅ bench_pdf_pipeline built"

# =============================================================================
# benchmark-all: correctness checks + public UTF-8 throughput (see also: make benchmark)
# =============================================================================
benchmark-all: $(STATIC_LIB) $(BENCH_NORMALIZE_EXE) $(BENCH_UTF8_API_EXE)
	@echo ""
	@echo "╔══════════════════════════════════════════════════════════════╗"
	@echo "║              Unicode Engine — Full Benchmark Suite          ║"
	@echo "╚══════════════════════════════════════════════════════════════╝"
	@echo ""
	@echo "━━━ Phase 1: Correctness Tests ━━━"
	@echo ""
	@echo "🧪 [1/5] Test framework self-check..."
	@$(CC) $(CFLAGS) $(INCLUDES) -o $(BUILD_DIR)/test_framework_selfcheck tests/test_framework_selfcheck.c tests/test_framework.c -lm
	@$(BUILD_DIR)/test_framework_selfcheck
	@echo ""
	@echo "🧪 [2/5] Normalization correctness..."
	@mkdir -p $(BUILD_DIR)
	@$(CC) $(RELEASE_CFLAGS) $(INCLUDES) -o $(BUILD_DIR)/test_norm_correctness tests/test_normalization_correctness.c $(STATIC_LIB) -lm
	@$(BUILD_DIR)/test_norm_correctness
	@echo ""
	@echo "🧪 [3/5] UTF-8 case mapping..."
	@$(CC) $(CFLAGS) $(INCLUDES) -o $(BUILD_DIR)/test_utf8_case_ba tests/test_utf8_case.c tests/test_framework.c $(STATIC_LIB) -lm
	@$(BUILD_DIR)/test_utf8_case_ba
	@echo ""
	@echo "🧪 [4/5] Confusable LUT correctness..."
	@$(CC) $(RELEASE_CFLAGS) $(INCLUDES) -o $(BUILD_DIR)/test_confusables_lut tests/test_confusables_lut.c $(STATIC_LIB) -lm
	@$(BUILD_DIR)/test_confusables_lut
	@echo ""
	@echo "🧪 [5/5] SIMD optimizations..."
	@$(CC) $(RELEASE_CFLAGS) $(INCLUDES) -o $(BUILD_DIR)/test_simd_opt tests/test_simd_optimizations.c tests/test_framework.c $(STATIC_LIB) -lm
	@$(BUILD_DIR)/test_simd_opt
	@echo ""
	@echo "━━━ Phase 2: Normalization throughput (public UTF-8 API) ━━━"
	@echo ""
	@$(BENCH_NORMALIZE_EXE) $(BENCH_INPUTS)
	@echo ""
	@echo "━━━ Phase 3: Full public UTF-8 API throughput ━━━"
	@echo ""
	@$(BENCH_UTF8_API_EXE) $(BENCH_INPUTS)
	@echo ""
	@echo "╔══════════════════════════════════════════════════════════════╗"
	@echo "║              ✅ All benchmarks completed!                   ║"
	@echo "╚══════════════════════════════════════════════════════════════╝"

# Run tests
test: $(STATIC_LIB)
	@echo "🧪 Running Unicode Library Tests..."
	@mkdir -p $(BUILD_DIR)
	@echo "Testing Indic Scripts..."
	@gcc $(CFLAGS) $(INCLUDES) -o $(BUILD_DIR)/test_indic_scripts tests/test_indic_scripts.c $(STATIC_LIB) -lm
	@$(BUILD_DIR)/test_indic_scripts
	@echo "✅ All tests completed successfully"

# Conformance tests
test-conformance: $(STATIC_LIB)
	@echo "🧪 Running Unicode Conformance Tests..."
	@mkdir -p $(BUILD_DIR)
	gcc $(CFLAGS) $(INCLUDES) -o $(BUILD_DIR)/test_conformance tests/test_conformance_main.c tests/test_conformance.c tests/test_framework.c $(STATIC_LIB) -lm
	@echo "🏃 Running conformance tests..."
	@$(BUILD_DIR)/test_conformance

# Normalization Conformance Test (UAX #15)
test-conformance-normalization: $(STATIC_LIB)
	@echo "🧪 Compiling Normalization Conformance Test..."
	@mkdir -p $(BUILD_DIR)
	gcc $(CFLAGS) $(INCLUDES) -o $(BUILD_DIR)/test_normalization tests/conformance/test_normalization.c $(STATIC_LIB) -lm
	@echo "🏃 Running Normalization Conformance Test..."
	@$(BUILD_DIR)/test_normalization

# Grapheme Break Conformance Test (UAX #29)
test-conformance-grapheme: $(STATIC_LIB)
	@echo "🧪 Compiling Grapheme Break Conformance Test..."
	@mkdir -p $(BUILD_DIR)
	gcc $(CFLAGS) $(INCLUDES) -o $(BUILD_DIR)/test_grapheme_break tests/conformance/test_grapheme_break.c $(STATIC_LIB) -lm
	@echo "🏃 Running Grapheme Break Conformance Test..."
	@$(BUILD_DIR)/test_grapheme_break

# Word Break Conformance Test (UAX #29)
test-conformance-word: $(STATIC_LIB)
	@echo "🧪 Compiling Word Break Conformance Test..."
	@mkdir -p $(BUILD_DIR)
	gcc $(CFLAGS) $(INCLUDES) -o $(BUILD_DIR)/test_word_break tests/conformance/test_word_break.c $(STATIC_LIB) -lm
	@echo "🏃 Running Word Break Conformance Test..."
	@$(BUILD_DIR)/test_word_break

# Sentence Break Conformance Test (UAX #29)
test-conformance-sentence: $(STATIC_LIB)
	@echo "🧪 Compiling Sentence Break Conformance Test..."
	@mkdir -p $(BUILD_DIR)
	gcc $(CFLAGS) $(INCLUDES) -o $(BUILD_DIR)/test_sentence_break tests/conformance/test_sentence_break.c $(STATIC_LIB) -lm
	@echo "🏃 Running Sentence Break Conformance Test..."
	@$(BUILD_DIR)/test_sentence_break

# Run all conformance tests (UAX #9 Bidi reordering is out of scope; see README Non-Goals)
test-conformance-all: test-conformance-normalization test-conformance-grapheme test-conformance-word test-conformance-sentence
	@echo "✅ All conformance tests completed!"

# PDF Normalize tool (MuPDF + Decoder) — built with release flags + pthreads
pdf-normalize: $(STATIC_LIB)
	@echo "📄 Building PDF Normalize Tool (release)..."
	@mkdir -p $(BUILD_DIR)
	$(CC) $(RELEASE_CFLAGS) $(INCLUDES) $(MUPDF_CFLAGS) -o $(PDF_NORMALIZE_EXE) tools/pdf_normalize.c $(STATIC_LIB) $(MUPDF_LDFLAGS) -lpthread -lm
	@echo "✅ PDF Normalize tool built: $(PDF_NORMALIZE_EXE)"
	@echo "   Usage: $(PDF_NORMALIZE_EXE) input.pdf -o output.txt"
	@echo "   Usage: $(PDF_NORMALIZE_EXE) ./pdfs/ -o ./output/ -j 8"

# Text Normalize tool (Decoder only, for plain text files)
text-normalize: $(STATIC_LIB)
	@echo "📝 Building Text Normalize Tool (release)..."
	@mkdir -p $(BUILD_DIR)
	$(CC) $(RELEASE_CFLAGS) $(INCLUDES) -o $(BUILD_DIR)/text_normalize tools/text_normalize.c $(STATIC_LIB) -lm
	@echo "✅ Text Normalize tool built: $(BUILD_DIR)/text_normalize"

# PDF OCR tool (Apple Vision framework, Swift)
pdf-ocr:
	@echo "🔍 Building PDF OCR Tool..."
	@mkdir -p $(BUILD_DIR)
	swiftc -O -o $(BUILD_DIR)/pdf_ocr tools/pdf_ocr.swift -framework PDFKit -framework Vision -framework CoreGraphics -framework Foundation
	@echo "✅ PDF OCR tool built: $(BUILD_DIR)/pdf_ocr"

# Build all text extraction tools
all-tools: pdf-normalize text-normalize pdf-ocr
	@echo ""
	@echo "🎉 All tools built:"
	@echo "   $(BUILD_DIR)/pdf_normalize  — MuPDF text extraction + Decoder"
	@echo "   $(BUILD_DIR)/text_normalize — Decoder normalization for plain text"
	@echo "   $(BUILD_DIR)/pdf_ocr        — Apple Vision OCR for image-based PDFs"
	@echo "   tools/extract_text.sh       — Unified wrapper (MuPDF + OCR fallback)"

# Test properties module
test-properties: $(STATIC_LIB)
	@echo "🧪 Testing Properties Module..."
	@mkdir -p $(BUILD_DIR)
	gcc $(CFLAGS) $(INCLUDES) tests/test_properties.c tests/test_framework.c $(STATIC_LIB) -o $(BUILD_DIR)/test_properties
	@echo "✅ Properties test compiled successfully"
	@echo "🏃 Running Properties test..."
	@$(BUILD_DIR)/test_properties

# Test full public API (unicode.h §4–§15)
test-public-api: $(STATIC_LIB)
	@echo "🧪 Testing Full Public API..."
	@mkdir -p $(BUILD_DIR)
	gcc $(CFLAGS) $(INCLUDES) tests/test_public_api.c tests/test_framework.c $(STATIC_LIB) -o $(BUILD_DIR)/test_public_api
	@echo "✅ Public API test compiled successfully"
	@echo "🏃 Running Public API test..."
	@$(BUILD_DIR)/test_public_api

# Test framework self-check
test-framework:
	@echo "🧪 Testing Framework Assertion Failures..."
	@mkdir -p $(BUILD_DIR)
	gcc $(CFLAGS) $(INCLUDES) tests/test_framework_selfcheck.c tests/test_framework.c -o $(BUILD_DIR)/test_framework_selfcheck
	@$(BUILD_DIR)/test_framework_selfcheck

# Test UTF-8 case conversion
test-utf8-case: $(STATIC_LIB)
	@echo "🧪 Testing UTF-8 Case Conversion..."
	@mkdir -p $(BUILD_DIR)
	gcc $(CFLAGS) $(INCLUDES) tests/test_utf8_case.c tests/test_framework.c $(STATIC_LIB) -o $(BUILD_DIR)/test_utf8_case
	@echo "✅ UTF-8 case test compiled successfully"
	@echo "🏃 Running UTF-8 case test..."
	@$(BUILD_DIR)/test_utf8_case

# Test case folding properties
test-case-folding-properties: $(STATIC_LIB)
	@echo "🧪 Testing Case Folding Properties..."
	@mkdir -p $(BUILD_DIR)
	gcc $(CFLAGS) $(INCLUDES) tests/test_case_folding_properties.c tests/test_framework.c $(STATIC_LIB) -o $(BUILD_DIR)/test_case_folding_properties
	@$(BUILD_DIR)/test_case_folding_properties

# Test case folding extended
test-case-folding-extended: $(STATIC_LIB)
	@echo "🧪 Testing Case Folding Extended..."
	@mkdir -p $(BUILD_DIR)
	gcc $(CFLAGS) $(INCLUDES) tests/test_case_folding_extended.c tests/test_framework.c $(STATIC_LIB) -o $(BUILD_DIR)/test_case_folding_extended
	@$(BUILD_DIR)/test_case_folding_extended

# Test confusables
test-confusables: $(STATIC_LIB)
	@echo "🧪 Testing Confusables..."
	@mkdir -p $(BUILD_DIR)
	gcc $(CFLAGS) $(INCLUDES) tests/test_confusables.c tests/test_framework.c $(STATIC_LIB) -o $(BUILD_DIR)/test_confusables
	@$(BUILD_DIR)/test_confusables

# Test error handling
test-error-handling: $(STATIC_LIB)
	@echo "🧪 Testing Error Handling..."
	@mkdir -p $(BUILD_DIR)
	gcc $(CFLAGS) $(INCLUDES) tests/test_error_handling.c tests/test_framework.c $(STATIC_LIB) -o $(BUILD_DIR)/test_error_handling
	@$(BUILD_DIR)/test_error_handling

# Test normalization properties
test-normalization-properties: $(STATIC_LIB)
	@echo "🧪 Testing Normalization Properties..."
	@mkdir -p $(BUILD_DIR)
	gcc $(CFLAGS) $(INCLUDES) tests/test_normalization_properties.c tests/test_framework.c $(STATIC_LIB) -o $(BUILD_DIR)/test_normalization_properties
	@$(BUILD_DIR)/test_normalization_properties


# Test coverage audit
test-coverage-audit: $(STATIC_LIB)
	@echo "🧪 Testing Coverage Audit..."
	@mkdir -p $(BUILD_DIR)
	gcc $(CFLAGS) $(INCLUDES) tests/test_coverage_audit.c tests/test_framework.c $(STATIC_LIB) -o $(BUILD_DIR)/test_coverage_audit
	@$(BUILD_DIR)/test_coverage_audit

# Run all unit tests
test-all: $(STATIC_LIB)
	@echo "🧪 Running All Unit Tests..."
	@$(MAKE) test-framework
	@$(MAKE) test-properties
	@$(MAKE) test-public-api

	@$(MAKE) test-case-folding-properties
	@$(MAKE) test-normalization-properties
	@$(MAKE) test-coverage-audit
	@$(MAKE) test-case-folding-extended
	@$(MAKE) test-confusables
	@$(MAKE) test-error-handling
	@$(MAKE) test_simd_correctness
	@$(MAKE) test_simd_optimizations
	@echo "✅ All unit tests completed"

# Test SIMD correctness
test_simd_correctness: $(STATIC_LIB)
	@echo "🧪 Testing SIMD Correctness..."
	@mkdir -p $(BUILD_DIR)
	gcc $(CFLAGS) $(INCLUDES) tests/test_simd_correctness.c tests/test_framework.c $(STATIC_LIB) -o $(BUILD_DIR)/test_simd_correctness
	@$(BUILD_DIR)/test_simd_correctness

# Test SIMD optimizations
test_simd_optimizations: $(STATIC_LIB)
	@echo "🧪 Testing SIMD Optimizations..."
	@mkdir -p $(BUILD_DIR)
	gcc $(CFLAGS) $(INCLUDES) tests/test_simd_optimizations.c tests/test_framework.c $(STATIC_LIB) -o $(BUILD_DIR)/test_simd_optimizations
	@$(BUILD_DIR)/test_simd_optimizations

# Test African scripts
test-african-scripts: $(STATIC_LIB)
	@echo "🧪 Testing African Scripts..."
	@mkdir -p $(BUILD_DIR)
	gcc $(CFLAGS) $(INCLUDES) tests/test_african_scripts.c $(STATIC_LIB) -o $(BUILD_DIR)/test_african_scripts
	@echo "✅ African Scripts test compiled successfully"
	@echo "🏃 Running African Scripts test..."
	@$(BUILD_DIR)/test_african_scripts

# Test script unification engine
test-script-unification: $(STATIC_LIB)
	@echo "🧪 Testing Script Unification Engine..."
	@mkdir -p $(BUILD_DIR)
	gcc $(CFLAGS) $(INCLUDES) tests/test_script_unification.c $(STATIC_LIB) -o $(BUILD_DIR)/test_script_unification
	@echo "🏃 Running Script Unification test..."
	@$(BUILD_DIR)/test_script_unification

# Test UTF-8/16/32 encoding boundary cases
test-utf-encoding: $(STATIC_LIB)
	@echo "🧪 Testing UTF Encoding boundary cases..."
	@mkdir -p $(BUILD_DIR)
	gcc $(CFLAGS) $(INCLUDES) tests/test_utf_encoding.c $(STATIC_LIB) -o $(BUILD_DIR)/test_utf_encoding
	@echo "🏃 Running UTF Encoding test..."
	@$(BUILD_DIR)/test_utf_encoding

# Test file (generic)
test-file: $(BUILD_DIR)/test_kitap
	@if [ -z "$(FILE)" ]; then \
		echo "❌ Error: Please specify a file using FILE=path/to/file.txt"; \
		exit 1; \
	fi
	@echo "📖 Testing with file: $(FILE)..."
	@$(BUILD_DIR)/test_kitap "$(FILE)"

# Test with kitap.txt
test-kitap: $(BUILD_DIR)/test_kitap
	@echo "📖 Running benchmark with kitap.txt..."
	@$(BUILD_DIR)/test_kitap data/kitap.txt

# Build test_kitap executable
$(BUILD_DIR)/test_kitap: tests/test_kitap.c $(STATIC_LIB)
	@echo "🔧 Building test_kitap benchmark..."
	@mkdir -p $(BUILD_DIR)
	$(CC) $(RELEASE_CFLAGS) $(INCLUDES) -DSTANDALONE_TEST -o $@ $^ -lm
	@echo "✅ test_kitap built successfully"

# Clean tests
clean-tests:
	@echo "🧹 Cleaning test files..."
	@rm -f tests/*.log tests/test_*
	@echo "✅ Test files cleaned"

# Build optimized libraries only (now same as main)
optimized: $(STATIC_LIB) $(SHARED_LIB)
	@echo "✅ Optimized libraries built successfully"

# Debug build
debug: CFLAGS = $(DEBUG_CFLAGS)
debug: $(STATIC_LIB)
	@echo "✅ Debug build completed"

# Release build
release: CFLAGS = $(RELEASE_CFLAGS)
release: $(STATIC_LIB)
	@echo "✅ Release build completed"
# =============================================================================
# WebAssembly Build (Emscripten)
# =============================================================================

WASM_BUILD_DIR = build/wasm
WASM_CC = emcc
WASM_AR = emar
WASM_CFLAGS = -std=c11 -O3 -D_GNU_SOURCE -DNDEBUG -msimd128
WASM_INCLUDES = $(INCLUDES)

# All sources except x86/ARM-specific SIMD (use wasm simd + generic)
WASM_SOURCES = $(shell find src -name "*.c" \
	! -path "*/async_streaming/*" ! -path "src/wasm/*" \
	! -name "*_demo.c" ! -name "*_example.c" \
	! -name "simd_avx2.c" ! -name "simd_sse2.c" ! -name "simd_neon.c") \
	$(wildcard generated/lut/*.c)

WASM_OBJECTS = $(WASM_SOURCES:%.c=$(WASM_BUILD_DIR)/obj/%.o)

WASM_EXPORTED_FUNCTIONS = \
	_decoder_init,_decoder_cleanup,_decoder_get_unicode_version, \
	_simd_is_available,_simd_get_cpu_info, \
	_decoder_is_valid_utf8,_decoder_utf8_length,_decoder_utf8_char_count, \
	_decoder_utf8_to_utf32,_decoder_utf32_to_utf8, \
	_decoder_utf8_to_utf16,_decoder_utf16_to_utf8, \
	_decoder_is_valid_utf16,_decoder_utf16_to_utf32,_decoder_utf32_to_utf16, \
	_decoder_get_category,_decoder_get_script,_decoder_get_script_name, \
	_decoder_is_letter,_decoder_is_digit,_decoder_is_whitespace, \
	_decoder_is_uppercase,_decoder_is_lowercase,_decoder_is_titlecase, \
	_decoder_is_alphabetic,_decoder_is_alphanumeric, \
	_decoder_is_number,_decoder_is_numeric,_decoder_is_punctuation, \
	_decoder_is_symbol,_decoder_is_mark,_decoder_is_control, \
	_decoder_is_combining,_decoder_get_combining_class, \
	_decoder_to_upper,_decoder_to_lower,_decoder_to_title, \
	_decoder_to_upper_full,_decoder_to_lower_full,_decoder_to_title_full, \
	_decoder_string_to_upper,_decoder_string_to_lower,_decoder_string_to_title, \
	_decoder_case_fold,_decoder_case_fold_full,_decoder_case_compare, \
	_decoder_normalize,_decoder_normalize_utf8,_decoder_is_normalized_utf8, \
	_decoder_is_normalized,_decoder_quick_check,_decoder_decompose,_decoder_compose, \
	_decoder_count_graphemes,_decoder_count_words,_decoder_count_sentences, \
	_decoder_next_grapheme,_decoder_next_word,_decoder_next_sentence, \
	_decoder_is_grapheme_boundary,_decoder_is_word_boundary,_decoder_is_sentence_boundary, \
	_decoder_is_confusable,_decoder_check_confusables, \
	_decoder_is_identifier_start,_decoder_is_identifier_continue, \
	_decoder_is_suspicious,_decoder_is_well_formed,_decoder_sanitize, \
	_decoder_get_block_name,_decoder_is_assigned,_decoder_is_surrogate, \
	_decoder_classify_codepoints, \
	_malloc,_free

$(WASM_BUILD_DIR)/obj/%.o: %.c
	@mkdir -p $(dir $@)
	$(PROGRESS) "🔨 Compiling WASM $(notdir $<)..."
	$(Q)$(WASM_CC) $(WASM_CFLAGS) $(WASM_INCLUDES) -c $< -o $@

$(WASM_BUILD_DIR)/libunicode.a: $(WASM_OBJECTS)
	@mkdir -p $(dir $@)
	@echo "🔧 Archiving WASM static library..."
	$(Q)$(WASM_AR) rcs $@ $(WASM_OBJECTS)
	@echo "✅ WASM static library built successfully"

wasm: $(WASM_BUILD_DIR)/decoder.js
	@cp generated/wasm/decoder.mjs $(WASM_BUILD_DIR)/decoder.mjs
	@cp generated/wasm/pre_tokenizer.mjs $(WASM_BUILD_DIR)/pre_tokenizer.mjs
	@echo "✅ WASM build completed"
	@echo "   📦 $(WASM_BUILD_DIR)/libunicode.a"
	@echo "   📦 $(WASM_BUILD_DIR)/decoder.wasm"
	@echo "   📦 $(WASM_BUILD_DIR)/decoder.js"
	@ls -lh $(WASM_BUILD_DIR)/decoder.wasm | awk '{print "   📐 Size:", $$5}'

$(WASM_BUILD_DIR)/decoder.js: $(WASM_BUILD_DIR)/libunicode.a
	@mkdir -p $(WASM_BUILD_DIR)
	@echo "🔨 Building WebAssembly module..."
	$(Q)$(WASM_CC) $(WASM_CFLAGS) $< \
		-s WASM=1 \
		-s MODULARIZE=1 \
		-s EXPORT_ES6=1 \
		-s EXPORT_NAME="DecoderModule" \
		-s EXPORTED_FUNCTIONS='[$(WASM_EXPORTED_FUNCTIONS)]' \
		-s EXPORTED_RUNTIME_METHODS='["ccall","cwrap","UTF8ToString","stringToUTF8","lengthBytesUTF8","stackAlloc","stackSave","stackRestore","HEAPU8","HEAPU32","HEAP32","getValue","setValue"]' \
		-s ALLOW_MEMORY_GROWTH=1 \
		-s INITIAL_MEMORY=16777216 \
		-s STACK_SIZE=1048576 \
		-s NO_EXIT_RUNTIME=1 \
		-s ENVIRONMENT='web,worker,node' \
		-o $@

wasm-dist: wasm
	@echo "📦 Creating WASM distribution bundle in dist/wasm..."
	@mkdir -p dist/wasm/include
	@cp $(WASM_BUILD_DIR)/libunicode.a dist/wasm/
	@cp $(WASM_BUILD_DIR)/decoder.js dist/wasm/
	@cp $(WASM_BUILD_DIR)/decoder.wasm dist/wasm/
	@cp $(WASM_BUILD_DIR)/decoder.mjs dist/wasm/
	@cp $(WASM_BUILD_DIR)/pre_tokenizer.mjs dist/wasm/
	@cp $(INCLUDE_DIR)/*.h dist/wasm/include/
	@echo "✅ WASM distribution ready in dist/wasm/"

wasm-clean:
	@rm -rf $(WASM_BUILD_DIR)
	@rm -rf dist/wasm
	@echo "🧹 WASM build cleaned"

# Phony targets
.PHONY: all lib clean install uninstall info help shared optimized benchmark bench-api benchmark-boundaries benchmark-pdf benchmark-all debug release clean-data test clean-tests \
	generate-script-tables generate-emoji-lut generate-boundary-tables generate-block-tables generate-chardb-tables \
	generate-general-category generate-normalization-tables generate-case-tables generate-confusables regenerate-lut \
	download-ucd ensure-ucd ensure-lut wasm wasm-dist wasm-clean pdf-normalize text-normalize pdf-ocr all-tools \
	test-all test-properties test-public-api test-utf8-case test-conformance test-conformance-all \
	test-conformance-normalization test-conformance-grapheme test-conformance-word test-conformance-sentence \
	lint inspect inspect-open inspect-json inspect-sarif inspect-fixlist compile-commands format docs coverage check install-deps
