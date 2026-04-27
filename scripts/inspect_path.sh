#!/usr/bin/env bash

set -euo pipefail

usage() {
    cat <<'EOF'
Usage:
  scripts/inspect_path.sh <path> [report-file]

Examples:
  scripts/inspect_path.sh src/algorithms/normalization
  scripts/inspect_path.sh src/core build/inspect-core.txt

Environment:
  INSPECT_MODE=auto|direct|project
    auto    : try compile_commands.json first, fall back to direct scan
    direct  : ignore compile_commands.json and scan the path directly
    project : require compile_commands.json; fall back only if it is stale
  INSPECT_FORMAT=text|json|sarif
  INSPECT_SEVERITIES=error,warning,style,performance,portability,information
  INSPECT_VIEW=report|fixlist
  INSPECT_OPEN=0|1
  INSPECT_PAGER="<command>"
EOF
}

if [[ $# -lt 1 || $# -gt 2 ]]; then
    usage >&2
    exit 2
fi

ROOT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)
cd "$ROOT_DIR"

TARGET_PATH=${1#./}
REPORT_PATH=${2:-}
INSPECT_MODE=${INSPECT_MODE:-auto}
INSPECT_FORMAT=${INSPECT_FORMAT:-text}
INSPECT_SEVERITIES=${INSPECT_SEVERITIES:-error,warning,style,performance,portability,information}
INSPECT_VIEW=${INSPECT_VIEW:-report}
INSPECT_OPEN=${INSPECT_OPEN:-0}
INSPECT_PAGER=${INSPECT_PAGER:-}

if [[ ! -e "$TARGET_PATH" ]]; then
    echo "❌ Inspect target not found: $TARGET_PATH" >&2
    exit 1
fi

if ! command -v cppcheck >/dev/null 2>&1; then
    echo "❌ cppcheck not found. Install with: brew install cppcheck" >&2
    exit 1
fi

if ! command -v jq >/dev/null 2>&1; then
    echo "❌ jq not found. Install with: brew install jq" >&2
    exit 1
fi

case "$INSPECT_FORMAT" in
    text|json|sarif) ;;
    *)
        echo "❌ Unsupported INSPECT_FORMAT: $INSPECT_FORMAT" >&2
        exit 2
        ;;
esac

case "$INSPECT_VIEW" in
    report|fixlist) ;;
    *)
        echo "❌ Unsupported INSPECT_VIEW: $INSPECT_VIEW" >&2
        exit 2
        ;;
esac

if [[ -z "$REPORT_PATH" ]]; then
    SAFE_NAME=$(printf '%s' "$TARGET_PATH" | tr '/ ' '__')
    if [[ "$INSPECT_VIEW" == "fixlist" ]]; then
        REPORT_PATH="build/fixlist-${SAFE_NAME}.txt"
    else
        case "$INSPECT_FORMAT" in
            text) REPORT_PATH="build/inspect-${SAFE_NAME}.txt" ;;
            json) REPORT_PATH="build/inspect-${SAFE_NAME}.json" ;;
            sarif) REPORT_PATH="build/inspect-${SAFE_NAME}.sarif" ;;
        esac
    fi
fi

mkdir -p "$(dirname "$REPORT_PATH")"

CPPFLAGS=(
    --enable=warning,style,performance,portability,information
    --check-level=exhaustive
    --inline-suppr
    --std=c11
    --quiet
    --suppress=checkersReport
    --suppress=missingIncludeSystem
    --suppress=unusedFunction
    --suppress=unmatchedSuppression
    $'--template={file}\t{line}\t{column}\t{severity}\t{id}\t{message}'
)

DIRECT_FLAGS=(
    -Iinclude
    -Isrc
    -Isrc/api
    -Isrc/core
    -Isrc/platform
    -Isrc/internal
    -Isrc/algorithms
    -Isrc/utils
    -Igenerated/lut
    -Igenerated/enums
)

compile_db_is_usable() {
    local sample_count=0
    local missing_count=0
    local directory=""
    local file=""

    [[ -f compile_commands.json ]] || return 1

    while IFS=$'\t' read -r directory file; do
        [[ -n "$directory" && -n "$file" ]] || continue
        sample_count=$((sample_count + 1))
        if [[ ! -e "$directory/$file" ]]; then
            missing_count=$((missing_count + 1))
        fi
    done < <(jq -r '.[0:25][] | [.directory, .file] | @tsv' compile_commands.json 2>/dev/null || true)

    [[ $sample_count -gt 0 && $missing_count -eq 0 ]]
}

filter_report() {
    awk -F '\t' -v allowed="$INSPECT_SEVERITIES" '
        BEGIN {
            count = split(allowed, raw, ",");
            for (i = 1; i <= count; i++) {
                gsub(/^[[:space:]]+|[[:space:]]+$/, "", raw[i]);
                keep[raw[i]] = 1;
            }
        }
        NF >= 6 && ($4 in keep) { print }
    ' "$RAW_REPORT" > "$FILTERED_REPORT"
}

emit_text_report() {
    awk -F '\t' '
        {
            message = $6;
            for (i = 7; i <= NF; i++) {
                message = message "\t" $i;
            }
            line = ($2 == "" ? "0" : $2);
            column = ($3 == "" ? "0" : $3);
            printf "%s:%s:%s: %s: %s [%s]\n", $1, line, column, $4, message, $5;
        }
    ' "$FILTERED_REPORT" > "$REPORT_PATH"
}

emit_json_report() {
    jq -R -s '
        def record:
            split("\t") as $f
            | {
                file: ($f[0] // ""),
                line: (if (($f[1] // "") == "") then 0 else ($f[1] | tonumber) end),
                column: (if (($f[2] // "") == "") then 0 else ($f[2] | tonumber) end),
                severity: ($f[3] // ""),
                id: ($f[4] // ""),
                message: (($f[5:] // []) | join("\t"))
            };
        split("\n")
        | map(select(length > 0) | record)
    ' "$FILTERED_REPORT" > "$REPORT_PATH"
}

emit_sarif_report() {
    jq -R -s '
        def record:
            split("\t") as $f
            | {
                file: ($f[0] // ""),
                line: (if (($f[1] // "") == "") then 1 else ($f[1] | tonumber) end),
                column: (if (($f[2] // "") == "") then 1 else ($f[2] | tonumber) end),
                severity: ($f[3] // ""),
                id: ($f[4] // ""),
                message: (($f[5:] // []) | join("\t"))
            };
        def level($severity):
            if $severity == "error" then "error"
            elif $severity == "warning" then "warning"
            else "note"
            end;
        split("\n")
        | map(select(length > 0) | record) as $items
        | {
            version: "2.1.0",
            "$schema": "https://json.schemastore.org/sarif-2.1.0.json",
            runs: [
                {
                    tool: {
                        driver: {
                            name: "cppcheck",
                            informationUri: "https://cppcheck.sourceforge.io/",
                            rules: (
                                $items
                                | map({
                                    id: .id,
                                    name: .id,
                                    shortDescription: { text: .id },
                                    properties: { severity: .severity }
                                })
                                | unique_by(.id)
                            )
                        }
                    },
                    results: (
                        $items
                        | map({
                            ruleId: .id,
                            level: level(.severity),
                            message: { text: .message },
                            locations: [
                                {
                                    physicalLocation: {
                                        artifactLocation: { uri: .file },
                                        region: {
                                            startLine: .line,
                                            startColumn: .column
                                        }
                                    }
                                }
                            ],
                            properties: { severity: .severity }
                        })
                    )
                }
            ]
        }
    ' "$FILTERED_REPORT" > "$REPORT_PATH"
}

emit_fixlist_report() {
    {
        echo "Inspect Fixlist"
        echo "Path: $TARGET_PATH"
        echo "Mode: $MODE_USED"
        echo "Severities: $INSPECT_SEVERITIES"
        echo
        echo "Summary:"
        echo "  total: $TOTAL_ISSUES"
        echo "  error: $ERRORS"
        echo "  warning: $WARNINGS"
        echo "  style: $STYLES"
        echo "  performance: $PERFORMANCE"
        echo "  portability: $PORTABILITY"
        echo "  information: $INFO"

        if [[ "$TOTAL_ISSUES" -gt 0 ]]; then
            echo
            echo "Top Rule IDs:"
            awk -F '\t' '{ count[$5]++ } END { for (id in count) printf "%d\t%s\n", count[id], id }' \
                "$FILTERED_REPORT" | sort -nr | head -n 20 | \
                awk -F '\t' '{ printf "  %s %s\n", $1, $2 }'

            echo
            echo "Files With Most Issues:"
            awk -F '\t' '{ count[$1]++ } END { for (file in count) printf "%d\t%s\n", count[file], file }' \
                "$FILTERED_REPORT" | sort -nr | head -n 20 | \
                awk -F '\t' '{ printf "  %s %s\n", $1, $2 }'

            echo
            echo "Grouped Findings:"
            awk -F '\t' '
                {
                    key = $4 "\t" $5;
                    count[key]++;
                    if (!(key in sample)) {
                        message = $6;
                        for (i = 7; i <= NF; i++) {
                            message = message "\t" $i;
                        }
                        sample[key] = $1 ":" ($2 == "" ? "0" : $2) ": " message;
                    }
                }
                END {
                    for (key in count) {
                        split(key, parts, "\t");
                        printf "%d\t%s\t%s\t%s\n", count[key], parts[1], parts[2], sample[key];
                    }
                }
            ' "$FILTERED_REPORT" | sort -nr | head -n 30 | \
                awk -F '\t' '{ printf "  [%s] %s x%s\n    %s\n", $2, $3, $1, $4 }'
        fi
    } > "$REPORT_PATH"
}

open_report() {
    echo "📖 Opening report: $REPORT_PATH"

    if [[ -n "$INSPECT_PAGER" ]]; then
        eval "$INSPECT_PAGER \"\$REPORT_PATH\""
        return
    fi

    if [[ -t 0 && -t 1 ]]; then
        if command -v bat >/dev/null 2>&1; then
            bat --paging=always --style=plain "$REPORT_PATH"
            return
        fi
        if command -v batcat >/dev/null 2>&1; then
            batcat --paging=always --style=plain "$REPORT_PATH"
            return
        fi
        if command -v less >/dev/null 2>&1; then
            less -R "$REPORT_PATH"
            return
        fi
    fi

    cat "$REPORT_PATH"
}

MODE_USED="direct"
FILTER_PATH="$TARGET_PATH"
if [[ -d "$TARGET_PATH" ]]; then
    FILTER_PATH="${TARGET_PATH%/}/*"
fi

RAW_REPORT=$(mktemp)
FILTERED_REPORT=$(mktemp)
trap 'rm -f "$RAW_REPORT" "$FILTERED_REPORT"' EXIT

echo "🔍 Inspecting: $TARGET_PATH"
echo "📄 Report: $REPORT_PATH"

set +e
if [[ "$INSPECT_MODE" != "direct" ]] && compile_db_is_usable; then
    MODE_USED="project"
    echo "🧭 Mode: compile_commands.json"
    cppcheck --project=compile_commands.json "--file-filter=$FILTER_PATH" "${CPPFLAGS[@]}" \
        2> "$RAW_REPORT"
    STATUS=$?
else
    if [[ "$INSPECT_MODE" != "direct" && -f compile_commands.json ]]; then
        echo "⚠️  compile_commands.json stale görünüyor; direct moda düşüldü." >&2
        echo "    Yenilemek için: make compile-commands" >&2
    fi
    echo "🧭 Mode: direct include scan"
    cppcheck "${CPPFLAGS[@]}" "${DIRECT_FLAGS[@]}" "$TARGET_PATH" 2> "$RAW_REPORT"
    STATUS=$?
fi
set -e

filter_report

TOTAL_ISSUES=$(awk 'END { print NR + 0 }' "$FILTERED_REPORT")
ERRORS=$(awk -F '\t' '$4 == "error" { count++ } END { print count + 0 }' "$FILTERED_REPORT")
WARNINGS=$(awk -F '\t' '$4 == "warning" { count++ } END { print count + 0 }' "$FILTERED_REPORT")
STYLES=$(awk -F '\t' '$4 == "style" { count++ } END { print count + 0 }' "$FILTERED_REPORT")
PERFORMANCE=$(awk -F '\t' '$4 == "performance" { count++ } END { print count + 0 }' "$FILTERED_REPORT")
PORTABILITY=$(awk -F '\t' '$4 == "portability" { count++ } END { print count + 0 }' "$FILTERED_REPORT")
INFO=$(awk -F '\t' '$4 == "information" { count++ } END { print count + 0 }' "$FILTERED_REPORT")

if [[ "$INSPECT_VIEW" == "fixlist" ]]; then
    emit_fixlist_report
else
    case "$INSPECT_FORMAT" in
        text) emit_text_report ;;
        json) emit_json_report ;;
        sarif) emit_sarif_report ;;
    esac
fi

echo "📊 Summary:"
echo "  total: $TOTAL_ISSUES"
echo "  error: $ERRORS"
echo "  warning: $WARNINGS"
echo "  style: $STYLES"
echo "  performance: $PERFORMANCE"
echo "  portability: $PORTABILITY"
echo "  information: $INFO"
echo "  mode: $MODE_USED"
echo "  format: $INSPECT_FORMAT"
echo "  view: $INSPECT_VIEW"

if [[ $STATUS -ne 0 ]]; then
    echo "❌ cppcheck exited with status $STATUS" >&2
    exit "$STATUS"
fi

echo "✅ Inspect report written to $REPORT_PATH"

if [[ "$INSPECT_OPEN" == "1" ]]; then
    open_report
fi
