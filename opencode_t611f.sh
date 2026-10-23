#!/usr/bin/env bash
# ============================================================
# Focused opencode loop for T611f (exact fanout parity, Issue508).
#
# Unlike loop_migration.sh this script NEVER commits, resets, checks out or
# cleans anything: the working tree is only changed by opencode itself.
#
# Each iteration:
#   1. runs one fresh opencode session with the T611f prompt + feedback from
#      the previous iteration (gate failures, oracle output, diff stat)
#   2. runs the gate itself: build, ctest, run_tests
#   3. if green, runs the oracle (BatchFanoutOracleTest.MatchesTheJavaOutcomeExactly)
#   4. stops when the oracle passes, when the model writes the BLOCKED file,
#      after N iterations without changes, or when ./STOP exists
#
# Usage: ./opencode_t611f.sh [--max N] [--model provider/model] [--timeout MIN] [--auto] [--dry-run]
#   LOOP_MODEL=opencode/big-pickle ./opencode_t611f.sh --auto --max 10
# Exit: 0 oracle passes · 1 max iterations · 3 blocked (see BLOCKED file) · 4 no progress
# Logs: .migration-logs/t611f-<time>-iter<N>.log
# ============================================================

set -u
set -o pipefail

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$PROJECT_DIR" || exit 1

LOG_DIR="$PROJECT_DIR/.migration-logs"
BLOCKED_FILE="$LOG_DIR/T611f.BLOCKED"
FEEDBACK_FILE="$LOG_DIR/t611f.feedback"
# The drill tools (maze_trace_drill.sh + patch_*.py) live in a temporary Claude
# scratchpad; copy them to a stable, gitignored place on first run.
DEBUG_SRC="${DEBUG_SRC:-/tmp/claude-1000/-home-anwer-projects-freerouting-cpp/d1639418-1d13-46e3-ad2a-5d666e8b119f/scratchpad}"
DEBUG_DIR="$LOG_DIR/t611f-debug"
BUILD_DIR="build"
JOBS="${JOBS:-12}"

MAX_ITERATIONS=10
MAX_NO_PROGRESS=2
MAX_PROVIDER_RETRIES=20
TIMEOUT_MIN=120
ORACLE_TIMEOUT_MIN=60
MODEL="${LOOP_MODEL:-opencode/big-pickle}"
OPENCODE_EXTRA_ARGS="${OPENCODE_EXTRA_ARGS:-}"
DRY_RUN=0

PROVIDER_ERROR_RE='Error from provider|Rate limit exceeded|rate_limit_error|overloaded_error|Too Many Requests|insufficient_quota|all_providers_exhausted|No available model|no_available_models|Service Unavailable|Insufficient wallet balance|insufficient_balance|Payment Required|Upstream request failed|Endpoint is unavailable|Upstream error|[Tt]emporarily overloaded|Streaming response failed|\[50[234]\]'

while [[ $# -gt 0 ]]; do
    case "$1" in
        --max)     MAX_ITERATIONS="$2"; shift 2 ;;
        --model)   MODEL="$2"; shift 2 ;;
        --timeout) TIMEOUT_MIN="$2"; shift 2 ;;
        --auto)    OPENCODE_EXTRA_ARGS="$OPENCODE_EXTRA_ARGS --auto"; shift ;;
        --dry-run) DRY_RUN=1; shift ;;
        -h|--help) awk 'NR>1 && /^set -u/{exit} NR>1' "$0"; exit 0 ;;
        *) echo "Unknown argument: $1" >&2; exit 64 ;;
    esac
done

log() { echo "[$(date '+%H:%M:%S')] $*"; }
die() { echo "ERROR: $*" >&2; exit 1; }

# ------------------------------------------------------------
# Prompt
# ------------------------------------------------------------

build_prompt() {
    cat <<EOF
Work only on T611f, "Exact fanout parity: enable BatchFanoutOracleTest.MatchesTheJavaOutcomeExactly", in $PROJECT_DIR (branch migration/dsn-parser-foundations). Java in java/app/freerouting/** is the source of truth.

Read first: CLAUDE.md, SOURCE_OF_TRUTH/TASKS.md (the T611f "- progress:" lines, the LATEST ones matter most), SOURCE_OF_TRUTH/01_MEMORY.md (gotcha 15), and the last two sections of docs/migration/MIGRATION_autoroute.md.

Goal: the oracle passes on all 5 boards. Issue143, Issue026, Issue558 and Issue034 already matched Java exactly; Issue508-DAC2020_bm05 differed (as of 85586a5: escaped 120/119, vias 44/43, traces 221/216; trace diff first divergence at record 6387, net 37, COMPLETE_ROOM initial_candidate: Java incomplete_bounds [(1514011,-1044336)..(1551911,-1014595)], C++ differs). Earlier sessions of this loop may have moved past that: trust the latest TASKS.md progress line and the feedback below.

Method: find the first divergence, find its cause, fix it, repeat.

Tools:
- Trace diff: $DEBUG_DIR/maze_trace_drill.sh <dsn> <out_dir> -mp 1. It patches Java classes with debug logs through the patch_*.py files next to it (DBG_NETTR, DBG_SPLIT, DBG_CYC, DBG_SPO, DBG_MND). Then: python3 tools/route_trace_diff.py <out>/java.log <out>/cpp.log
- Put trace output under $LOG_DIR/t611f-out/ (not in the repo tree).
- C++ only rerun: timeout 900 build/freerouting -de tests/data/Issue508-DAC2020_bm05.dsn -mt 1 -ll TRACE --debug.enable_detailed_logging=true -mp 1 -do <out>/cpp.ses > <out>/cpp.log
- Oracle: build/tests/BatchFanout_test --gtest_also_run_disabled_tests --gtest_filter='*MatchesTheJavaOutcomeExactly*'
- Debug method that worked: add the same temporary log to both Java (via a patch script in $DEBUG_DIR) and C++, compare, then remove the C++ debug code. Gotcha 15: C++ is_empty() treats degenerate octagons as empty, Java does not; use geometry::planar::java_is_empty / java_dimension. Use java_double_to_int for Java (int) casts of doubles.

Rules:
- Port faithfully. Keep Java quirks and mark them with "// Java parity:".
- Every fix gets a gtest that fails without the fix. Verify that by temporarily reverting the fix.
- Gate (this script also runs it after you finish): cmake --build build -j$JOBS, ctest --test-dir build -j$JOBS, build/tests/data/run_tests. All must be green.
- Never delete, skip or weaken a test. Keep the oracle test DISABLED unless it passes on all 5 boards.
- No git commit/reset/checkout/stash/clean. Do not revert files you did not change.
- If a fix needs more than about 700 Java lines, file a new task in SOURCE_OF_TRUTH/TASKS.md, make T611f depend on it, and stop.
- Before you finish, ALWAYS record progress: a "- progress:" line under T611f in SOURCE_OF_TRUTH/TASKS.md (what you found, what you fixed, the current oracle numbers and the new first divergence record) and a note in docs/migration/MIGRATION_autoroute.md. The next session starts from those notes with no other memory.
- If you hit a blocker that needs a human decision, write the reason to $BLOCKED_FILE and stop.

Keep going until Issue508 matches or you are blocked.
EOF
    if [[ -s "$FEEDBACK_FILE" ]]; then
        echo
        echo "Feedback from the loop script after the previous session:"
        echo "-----"
        cat "$FEEDBACK_FILE"
        echo "-----"
    fi
}

# ------------------------------------------------------------
# opencode with provider-error backoff
# ------------------------------------------------------------

run_opencode() {
    local prompt="$1" logf="$2" retry=0 wait=60 rc start
    local -a args
    while :; do
        args=(run --title "T611f loop")
        [[ -n "$MODEL" ]] && args+=(--model "$MODEL")
        # shellcheck disable=SC2206
        [[ -n "${OPENCODE_EXTRA_ARGS// /}" ]] && args+=($OPENCODE_EXTRA_ARGS)
        start=0; [[ -f "$logf" ]] && start=$(wc -l < "$logf")
        timeout -k 60 "$((TIMEOUT_MIN * 60))" opencode "${args[@]}" "$prompt" 2>&1 | tee -a "$logf"
        rc=${PIPESTATUS[0]}
        [[ $rc -eq 124 ]] && log "opencode timed out after $TIMEOUT_MIN min (work so far is kept)"
        if tail -n +"$((start + 1))" "$logf" | grep -qiE 'Unrecognized flag|Unrecognized argument|unknown (flag|command)|No such model|model .* not found|invalid model'; then
            die "opencode rejected the command line (check --model / OPENCODE_EXTRA_ARGS) — see $logf"
        fi
        if tail -n +"$((start + 1))" "$logf" | tail -30 | grep -qE "$PROVIDER_ERROR_RE"; then
            retry=$((retry + 1))
            [[ $retry -gt $MAX_PROVIDER_RETRIES ]] && die "Provider errors persist — see $logf"
            log "Provider error — waiting ${wait}s (retry $retry/$MAX_PROVIDER_RETRIES)"
            sleep "$wait"; wait=$(( wait * 2 > 1800 ? 1800 : wait * 2 ))
            [[ -f STOP ]] && { log "STOP file found"; exit 0; }
            continue
        fi
        return "$rc"
    done
}

# ------------------------------------------------------------
# Gate + oracle (results go to $FEEDBACK_FILE for the next prompt)
# ------------------------------------------------------------

run_gate() {
    local logf="$1" out="$LOG_DIR/t611f.gate.tmp"
    cmake "$BUILD_DIR" >> "$logf" 2>&1
    if ! cmake --build "$BUILD_DIR" -j"$JOBS" > "$out" 2>&1; then
        cat "$out" >> "$logf"
        { echo "GATE: BUILD FAILED. Fix this first:"; grep -E 'error' "$out" | head -60; } >> "$FEEDBACK_FILE"
        return 1
    fi
    if ! ctest --test-dir "$BUILD_DIR" -j"$JOBS" --timeout 600 --output-on-failure > "$out" 2>&1; then
        cat "$out" >> "$logf"
        { echo "GATE: CTEST FAILED. Fix this first:"; tail -80 "$out"; } >> "$FEEDBACK_FILE"
        return 1
    fi
    log "ctest: $(grep -E 'tests passed' "$out")"
    if ! "$BUILD_DIR/tests/data/run_tests" > "$out" 2>&1; then
        cat "$out" >> "$logf"
        { echo "GATE: run_tests FAILED. Fix this first:"; tail -60 "$out"; } >> "$FEEDBACK_FILE"
        return 1
    fi
    echo "GATE: green (build, ctest, run_tests)." >> "$FEEDBACK_FILE"
    return 0
}

run_oracle() {
    local logf="$1" out="$LOG_DIR/t611f.oracle.tmp" rc
    timeout "$((ORACLE_TIMEOUT_MIN * 60))" "$BUILD_DIR/tests/BatchFanout_test" --gtest_also_run_disabled_tests \
        --gtest_filter='*MatchesTheJavaOutcomeExactly*' > "$out" 2>&1
    rc=$?
    cat "$out" >> "$logf"
    { echo "ORACLE (exit $rc), last lines:"; tail -40 "$out"; } >> "$FEEDBACK_FILE"
    return $rc
}

# ------------------------------------------------------------
# Main
# ------------------------------------------------------------

mkdir -p "$LOG_DIR"
if [[ ! -x "$DEBUG_DIR/maze_trace_drill.sh" ]]; then
    if [[ -x "$DEBUG_SRC/maze_trace_drill.sh" ]]; then
        mkdir -p "$DEBUG_DIR"
        cp "$DEBUG_SRC"/maze_trace_drill.sh "$DEBUG_SRC"/oracle.sh "$DEBUG_SRC"/patch_*.py "$DEBUG_DIR"/
        # The scripts reference each other by absolute scratchpad path; point them at the copy.
        sed -i "s#$DEBUG_SRC#$DEBUG_DIR#g" "$DEBUG_DIR"/*.sh "$DEBUG_DIR"/*.py
        log "Copied drill tools to $DEBUG_DIR"
    else
        log "WARNING: drill tools not found in $DEBUG_SRC (set DEBUG_SRC=...); tools/java_ref/maze_trace.sh still works"
    fi
fi

if [[ $DRY_RUN -eq 1 ]]; then
    build_prompt; exit 0
fi

command -v opencode >/dev/null || die "opencode not found in PATH"
[[ -f "$BLOCKED_FILE" ]] && die "$BLOCKED_FILE exists — resolve it and delete the file first:"$'\n'"$(cat "$BLOCKED_FILE")"
: > "$FEEDBACK_FILE"

STAMP="$(date '+%Y%m%d-%H%M%S')"
no_progress=0
prev_state="$(git diff HEAD | sha1sum)"

for ((ITER = 1; ITER <= MAX_ITERATIONS; ITER++)); do
    [[ -f STOP ]] && { log "STOP file found — exiting (rm STOP to resume)"; exit 0; }
    LOGF="$LOG_DIR/t611f-$STAMP-iter$ITER.log"
    echo; echo "============ T611f iteration $ITER/$MAX_ITERATIONS — log: $LOGF ============"

    prompt="$(build_prompt)"
    : > "$FEEDBACK_FILE"
    run_opencode "$prompt" "$LOGF"

    if [[ -f "$BLOCKED_FILE" ]]; then
        log "Model reported a blocker:"; cat "$BLOCKED_FILE"; exit 3
    fi

    state="$(git diff HEAD | sha1sum)"
    if [[ "$state" == "$prev_state" ]]; then
        no_progress=$((no_progress + 1))
        log "Session made no changes ($no_progress/$MAX_NO_PROGRESS)"
        echo "The previous session made NO changes to the repository. Make progress on the task." >> "$FEEDBACK_FILE"
        [[ $no_progress -ge $MAX_NO_PROGRESS ]] && { log "No progress — stopping for human review."; exit 4; }
        continue
    fi
    no_progress=0; prev_state="$state"

    echo "Uncommitted changes vs HEAD (yours and earlier sessions'):" >> "$FEEDBACK_FILE"
    git diff HEAD --stat | tail -30 >> "$FEEDBACK_FILE"

    if run_gate "$LOGF"; then
        if run_oracle "$LOGF"; then
            log "ORACLE PASSES on all boards — T611f done. Review the diff and commit when ready."
            exit 0
        fi
        log "Gate green, oracle still differs:"; tail -8 "$LOG_DIR/t611f.oracle.tmp"
    else
        log "Gate FAILED — feeding the failure to the next session"
    fi
done

log "Reached $MAX_ITERATIONS iterations without the oracle passing."
exit 1
