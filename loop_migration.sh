#!/usr/bin/env bash
# ============================================================
# Java -> C++ migration loop — one task per agent session, one or several agents.
#
# The work queue is SOURCE_OF_TRUTH/TASKS.md. Each iteration:
#   1. picks the first [ ]/[~] task whose deps are all [x]
#   2. runs one agent session (opencode, or Claude Code with --agent claude) on exactly that task
#   3. builds + runs ctest itself (the gate)
#   4. green -> commits "migration(Txxx): ..."; red -> retries with the failure
#      output, then rolls back and marks the task [!] blocked
#
# Usage: ./loop_migration.sh [--agent opencode|claude] [--workers N] [--effort LEVEL]
#                            [--max N] [--task T123] [--model M] [--fallback-model M] [--auto]
#                            [--attempts N] [--timeout MIN] [--budget USD] [--worktree-root DIR]
#                            [--dry-run] [--allow-dirty]
#   --agent           opencode (default) or claude (Claude Code CLI, `claude -p`)
#   --workers N       run N agents at once (default 1). N > 1: every worker gets its own git worktree
#                     (<repo>-loop/wN next to the repo, own build/ dir, ccache shared) and the script
#                     cherry-picks each green result into the current branch, re-running the gate when
#                     other work landed in between. 2-3 workers fit this 12-core / 8 GB machine.
#   --effort LEVEL    claude only: low (default), medium, high, xhigh, max
#   --model M         opencode: provider/model (default opencode/big-pickle);
#                     claude: alias or full name (sonnet, opus, fable, ...; default: your Claude default)
#   --fallback-model  opencode: switch to it when the primary keeps hitting provider errors;
#                     claude: passed to `claude --fallback-model`
#   --auto            opencode: --auto; claude: --permission-mode bypassPermissions
#                     (without it claude runs with acceptEdits + Bash/Read/Edit/Write/Glob/Grep allowed;
#                     git commit/reset/checkout/... are always denied)
#   --budget USD      claude only: --max-budget-usd per session (API-key billing)
#   --tag TAG         only tasks whose block has an indented "  - agent: ... TAG ..." line (LOOP_TAG)
#   Local model (Ollama on this machine): --model localllm/fr-qwen3-4b  (see tools/local_llm/README.md)
#                     needs --tag local or --task Txxx (a small model never gets the whole queue), forces one
#                     worker and a lean prompt, never falls back to a remote model unless --fallback-model is given.
#   e.g.  ./loop_migration.sh --model localllm/fr-qwen3-4b --tag local --max 5 --auto
#         ./loop_migration.sh --agent claude --workers 3 --max 6
#         ./loop_migration.sh --agent claude --model sonnet --effort low --dry-run --workers 3
# Stop gracefully: touch STOP   (checked between iterations; with workers: no new tasks, running ones finish)
# Extra flags: OPENCODE_EXTRA_ARGS="--auto" / CLAUDE_EXTRA_ARGS="--setting-sources project" (word-split)
# Env defaults: LOOP_AGENT, LOOP_WORKERS, LOOP_EFFORT, LOOP_MODEL, LOOP_FALLBACK_MODEL, LOOP_BUDGET_USD,
#               LOOP_WORKTREE_ROOT, LOOP_AVOID_OVERLAP (1 = don't run tasks naming the same src/ files together),
#               LOOP_JOBS (build/ctest parallelism of the gate; default nproc — use 4-6 with a local model), LOOP_TAG,
#               LOOP_MAX_LIMIT_WAIT (claude: longest wait for a usage limit to reset, default 21600 s)
# opencode reasoning effort is a MODEL variant (opencode >= 2 removed the --variant flag):
#   LOOP_MODEL="opencode/beam-free:high" ./loop_migration.sh
# Logs: .migration-logs/<time>-<task>[-wN]-try<k>.log (claude: one line per tool call, then the result)
# ============================================================

set -u
set -o pipefail

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$PROJECT_DIR" || exit 1

TASKS_FILE="SOURCE_OF_TRUTH/TASKS.md"
LOG_DIR="$PROJECT_DIR/.migration-logs"
STOP_FILE="$PROJECT_DIR/STOP"
BUILD_DIR="build"
JOBS="${LOOP_JOBS:-$(nproc 2>/dev/null || echo 4)}"

MAX_ITERATIONS=50
MAX_ATTEMPTS=3            # gate failures before a task is marked blocked
MAX_PROVIDER_RETRIES=20   # rate-limit / provider-error retries per attempt
MAX_CONSECUTIVE_BLOCKED=3
MAX_INTEGRATION_FAILS=2   # parallel mode: cherry-pick conflicts / red gates before a task is marked blocked
TIMEOUT_MIN=90
MAX_LIMIT_WAIT="${LOOP_MAX_LIMIT_WAIT:-21600}"   # claude: wait at most this many seconds for a usage limit to reset
FORCED_TASK=""
TAG="${LOOP_TAG:-}"
AGENT="${LOOP_AGENT:-opencode}"
WORKERS="${LOOP_WORKERS:-1}"
EFFORT="${LOOP_EFFORT:-low}"
CLAUDE_BUDGET="${LOOP_BUDGET_USD:-}"
CLAUDE_AUTO=0
WORKTREE_ROOT="${LOOP_WORKTREE_ROOT:-$(dirname "$PROJECT_DIR")/$(basename "$PROJECT_DIR")-loop}"
AVOID_OVERLAP="${LOOP_AVOID_OVERLAP:-1}"
# Free models only (see `opencode models`); override with --model / LOOP_MODEL.
# Default: opencode/big-pickle (free, no local server needed). Example override:
#   LOOP_MODEL="opencode/beam-free:high" ./loop_migration.sh
MODEL="${LOOP_MODEL:-opencode/big-pickle}"
FALLBACK_MODEL="${LOOP_FALLBACK_MODEL:-opencode/beam-free}"
MODEL_SET=0;    [[ -n "${LOOP_MODEL:-}" ]] && MODEL_SET=1
FALLBACK_SET=0; [[ -n "${LOOP_FALLBACK_MODEL:-}" ]] && FALLBACK_SET=1
FALLBACK_AFTER=3          # provider errors on the primary model before switching to the fallback
FREELLMAPI_URL="${FREELLMAPI_URL:-http://127.0.0.1:3001}"
DRY_RUN=0
ALLOW_DIRTY=0
# Extra flags for `opencode run` (word-split on use). Do NOT put --variant here:
# opencode >= 2 rejects it ("Unrecognized flag: --variant in command opencode run").
# Select reasoning effort through the model string instead (provider/model#variant).
OPENCODE_EXTRA_ARGS="${OPENCODE_EXTRA_ARGS:-}"
CLAUDE_EXTRA_ARGS="${CLAUDE_EXTRA_ARGS:-}"
CLAUDE_ALLOWED_TOOLS="Bash,Read,Edit,Write,Glob,Grep"
# The script owns git: these stay denied even with --auto (deny rules win over bypassPermissions).
CLAUDE_DENIED_TOOLS="Bash(git commit:*),Bash(git reset:*),Bash(git checkout:*),Bash(git switch:*),Bash(git restore:*),Bash(git clean:*),Bash(git stash:*),Bash(git rebase:*),Bash(git merge:*),Bash(git cherry-pick:*),Bash(git push:*),Bash(git worktree:*)"

COMMIT_PATHS=(src tests tools docs SOURCE_OF_TRUTH CMakeLists.txt JavaToCppClassMap.csv AGENTS.md CLAUDE.md)
# Also the free-endpoint outages seen on 2026-10-16/17 ("Upstream request failed: Endpoint is unavailable",
# "Streaming response failed: [503] Upstream error ... Service temporarily overloaded"); they used to count as
# failed attempts and marked T611/T611a/T611c [!] blocked without the model ever running.
PROVIDER_ERROR_RE='Error from provider|Rate limit exceeded|rate_limit_error|overloaded_error|Too Many Requests|insufficient_quota|all_providers_exhausted|No available model|no_available_models|Service Unavailable|Insufficient wallet balance|insufficient_balance|Payment Required|Upstream request failed|Endpoint is unavailable|Upstream error|[Tt]emporarily overloaded|Streaming response failed|\[50[234]\]'
# Claude Code: subscription limits and API errors (retried with backoff, never counted as a failed attempt).
CLAUDE_PROVIDER_ERROR_RE='^\[rate-limit\] status=rejected|Claude AI usage limit reached|[0-9]+-hour limit reached|[Ww]eekly limit reached|hit your (usage )?limit|usage limit reached|API Error: (429|500|502|503|504|529)|overloaded_error|rate_limit_error|Credit balance is too low|Request timed out|Connection error'
OPENCODE_MISCONFIG_RE='Unrecognized flag|Unrecognized argument|unknown (flag|command)|No such model|model .* not found|invalid model'
CLAUDE_MISCONFIG_RE="^error: (unknown option|option .* argument missing|too many arguments)|Invalid model|not a valid model|Not logged in|Please run /login|Invalid API key|authentication_error|OAuth token has expired"

while [[ $# -gt 0 ]]; do
    case "$1" in
        --max)         MAX_ITERATIONS="$2"; shift 2 ;;
        --task)        FORCED_TASK="$2"; shift 2 ;;
        --tag)         TAG="$2"; shift 2 ;;
        --model)       MODEL="$2"; MODEL_SET=1; shift 2 ;;
        --attempts)    MAX_ATTEMPTS="$2"; shift 2 ;;
        --timeout)     TIMEOUT_MIN="$2"; shift 2 ;;
        --dry-run)     DRY_RUN=1; shift ;;
        --allow-dirty) ALLOW_DIRTY=1; shift ;;
        --auto)        OPENCODE_EXTRA_ARGS="${OPENCODE_EXTRA_ARGS:-} --auto"; CLAUDE_AUTO=1; shift ;;
        --fallback-model) FALLBACK_MODEL="$2"; FALLBACK_SET=1; shift 2 ;;
        --agent)       AGENT="$2"; shift 2 ;;
        --workers)     WORKERS="$2"; shift 2 ;;
        --effort)      EFFORT="$2"; shift 2 ;;
        --budget)      CLAUDE_BUDGET="$2"; shift 2 ;;
        --worktree-root) WORKTREE_ROOT="$2"; shift 2 ;;
        [A-Z_]*=*)     export "${1?}"; shift ;;   # allow VAR=value after the command too
        -h|--help)     awk 'NR>1 && /^set -u/{exit} NR>1' "$0"; exit 0 ;;
        *) echo "Unknown argument: $1" >&2; exit 64 ;;
    esac
done

log()  { echo "[$(date '+%H:%M:%S')] $*"; }
die()  { echo "ERROR: $*" >&2; exit 1; }

case "$AGENT" in
    opencode) AGENT_DESC="opencode" ;;
    claude)
        # The opencode model defaults mean nothing to Claude Code.
        [[ $MODEL_SET -eq 0 ]] && MODEL=""
        [[ $FALLBACK_SET -eq 0 ]] && FALLBACK_MODEL=""
        case "$EFFORT" in low|medium|high|xhigh|max) ;; *) die "--effort must be low, medium, high, xhigh or max" ;; esac
        AGENT_DESC="claude, effort $EFFORT${MODEL:+, $MODEL}" ;;
    *) die "--agent must be opencode or claude" ;;
esac
[[ "$WORKERS" =~ ^[1-9][0-9]*$ ]] || die "--workers must be a positive integer"

# Local model (Ollama on this machine, see tools/local_llm/): one GPU and a ~20k-token context window.
LOCAL_MODEL=0
if [[ "$AGENT" == opencode && "$MODEL" == localllm/* ]]; then
    LOCAL_MODEL=1
    [[ "$WORKERS" -gt 1 ]] && die "a local model serves one request at a time: use --workers 1"
    [[ -z "$TAG" && -z "$FORCED_TASK" ]] && die "a local model only gets tagged tasks: pass --tag local (tasks with an \"  - agent: local\" line) or --task Txxx"
    # Do not send the repo to a remote model behind the user's back when the local one is down.
    [[ $FALLBACK_SET -eq 0 ]] && FALLBACK_MODEL=""
fi
WORKER_JOBS=$(( JOBS / WORKERS > 0 ? JOBS / WORKERS : 1 ))

# ------------------------------------------------------------
# TASKS.md parsing (relative paths: a worker reads the TASKS.md of its own worktree)
# ------------------------------------------------------------

# Print "<status> <id> <deps>" for every task line, e.g. "x T001 -" / "  T102 T101".
task_table() {
    awk '
        match($0, /^- \[(.)\] (T[0-9]+[a-z]?) \| deps: ([^|]*)\|/) {
            line = substr($0, RSTART, RLENGTH)
            st = substr(line, 4, 1); if (st == " ") st = "_"
            sub(/^- \[.\] /, "", line)
            split(line, parts, " \\| deps: ")
            id = parts[1]
            deps = parts[2]; sub(/[ |]+$/, "", deps); gsub(/ /, "", deps)
            if (deps == "") deps = "-"
            print st, id, deps
        }' "$TASKS_FILE"
}

# Todo/partial tasks whose deps are all done, in file order (first one only with "first").
eligible_tasks() {
    task_table | awk -v first="${1:-}" '
        { st[$2] = $1; deps[$2] = $3; order[++n] = $2 }
        # A dep that was split (T301 -> T301a, T301b) is done when all its parts are done.
        function dep_done(dep,   m, found) {
            if (dep in st) return st[dep] == "x"
            found = 0
            for (m = 1; m <= n; m++)
                if (order[m] ~ ("^" dep "[a-z]$")) { found = 1; if (st[order[m]] != "x") return 0 }
            return found
        }
        END {
            for (i = 1; i <= n; i++) {
                id = order[i]
                if (st[id] != "_" && st[id] != "~") continue
                ok = 1
                if (deps[id] != "-") {
                    k = split(deps[id], d, ",")
                    for (j = 1; j <= k; j++) if (!dep_done(d[j])) { ok = 0; break }
                }
                if (ok) { print id; if (first != "") exit }
            }
        }'
}

# True when the task block has an indented "  - agent: ... TAG ..." line.
task_has_tag() { task_block "$1" | grep -qE "^  - agent:.*\\b$2\\b"; }

# First todo/partial task whose deps are all done (and, with --tag, that carries the tag).
pick_task() {
    local t
    if [[ -z "$TAG" ]]; then eligible_tasks first; return; fi
    for t in $(eligible_tasks); do
        task_has_tag "$t" "$TAG" && { echo "$t"; return; }
    done
}

task_status() { task_table | awk -v id="$1" '$2 == id { print $1; exit }'; }

count_status() { task_table | awk -v s="$1" '$1 == s' | wc -l; }

# The task line plus its indented detail lines.
task_block() {
    awk -v id="$1" '
        $0 ~ "^- \\[.\\] " id " \\|" { on = 1; print; next }
        on && /^  / { print; next }
        on { exit }' "$TASKS_FILE"
}

task_title() { task_block "$1" | head -1 | sed -E 's/^- \[.\] [^|]*\|[^|]*\| *//'; }

# Done if the task itself is [x], or it was split and its first part (Txxxa) is [x].
task_outcome() {
    local id="$1" st
    st="$(task_status "$id")"
    if [[ -z "$st" ]]; then
        st="$(task_status "${id}a")"
        [[ "$st" == "x" ]] && { echo "split-done"; return; }
        [[ -n "$st" ]] && { echo "split-partial"; return; }
        echo "missing"; return
    fi
    case "$st" in
        x) echo "done" ;;
        "~") echo "partial" ;;
        "!") echo "blocked" ;;
        *) echo "todo" ;;
    esac
}

mark_blocked() {
    local id="$1" reason="$2"
    # Set the marker and insert a "- blocked:" line right after the task line.
    awk -v id="$id" -v reason="$reason" '
        $0 ~ "^- \\[.\\] " id " \\|" { sub(/^- \[.\]/, "- [!]"); print; print "  - blocked: " reason; next }
        { print }' "$TASKS_FILE" > "$TASKS_FILE.tmp" && mv "$TASKS_FILE.tmp" "$TASKS_FILE"
}

# ------------------------------------------------------------
# Build gate
# ------------------------------------------------------------

CONFIGURE_EXTRA=()   # parallel workers add the ccache launcher

ensure_configured() {
    [[ -f "$BUILD_DIR/Makefile" || -f "$BUILD_DIR/build.ninja" ]] && return 0
    log "Build directory not configured — running conan + cmake configure in $PWD"
    # The Conan cache is shared by every worktree; don't let two installs race on it.
    flock "$LOG_DIR/.conan.lock" conan install . --build=missing -of "$BUILD_DIR" &&
    cmake -B "$BUILD_DIR" -S . \
        -DCMAKE_TOOLCHAIN_FILE="$BUILD_DIR/build/Release/generators/conan_toolchain.cmake" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_POLICY_DEFAULT_CMP0091=NEW \
        -DCMAKE_PREFIX_PATH="$BUILD_DIR/build/Release/generators" \
        "${CONFIGURE_EXTRA[@]}"
}

# Runs build + ctest, appends output to $1, writes a failure excerpt to $2. Returns 0 on green.
run_gate() {
    local logf="$1" failf="$2" rc
    : > "$failf"
    {
        echo; echo "================ GATE: build ================"
    } >> "$logf"
    # Re-run cmake configure so new CMakeLists entries are picked up.
    cmake "$BUILD_DIR" >> "$logf" 2>&1
    if ! cmake --build "$BUILD_DIR" -j"$JOBS" > "$failf.build" 2>&1; then
        cat "$failf.build" >> "$logf"
        { echo "BUILD FAILED:"; grep -E 'error|Error' "$failf.build" | head -60; } > "$failf"
        rm -f "$failf.build"
        return 1
    fi
    tail -3 "$failf.build" >> "$logf"; rm -f "$failf.build"

    echo "================ GATE: ctest ================" >> "$logf"
    ctest --test-dir "$BUILD_DIR" -j"$JOBS" --timeout 600 --output-on-failure > "$failf.test" 2>&1
    rc=$?
    tail -40 "$failf.test" >> "$logf"
    if [[ $rc -ne 0 ]]; then
        { echo "TESTS FAILED:"; tail -80 "$failf.test"; } > "$failf"
        rm -f "$failf.test"
        return 1
    fi
    log "Gate: $(grep -E 'tests passed' "$failf.test")"
    rm -f "$failf.test"
    return 0
}

tree_changed() { [[ -n "$(git status --porcelain -- "${COMMIT_PATHS[@]}" 2>/dev/null)" ]]; }

# `git add` refuses the whole call when one pathspec matches nothing, so only pass paths that exist.
stage_commit_paths() {
    local p
    local -a present=()
    for p in "${COMMIT_PATHS[@]}"; do [[ -e "$p" ]] && present+=("$p"); done
    [[ ${#present[@]} -gt 0 ]] && git add -A -- "${present[@]}"
}

commit_task() {
    local id="$1" msg="$2"
    stage_commit_paths
    if git diff --cached --quiet; then
        log "Nothing to commit for $id"
        return 0
    fi
    git commit -q -m "migration($id): $msg

Automated by loop_migration.sh ($AGENT_DESC)." || die "git commit failed"
    log "Committed: $(git log --oneline -1)"
    local stray
    stray="$(git status --porcelain | grep -v '^??' | head -5)"
    [[ -n "$stray" ]] && log "WARNING: changes outside commit paths left uncommitted:"$'\n'"$stray"
}

rollback() {
    log "Rolling back working tree changes"
    git reset -q --hard HEAD
    git clean -fdq -- src tests tools docs
}

# ------------------------------------------------------------
# Prompt
# ------------------------------------------------------------

IN_WORKER=0   # set in parallel workers

# The "read first" part of the prompt. A local model has ~20k tokens of context, ~10k of them taken by
# opencode itself, so it gets a short list and a self-contained brief (SOURCE_OF_TRUTH/plans/local/<id>.md).
read_first_block() {
    local id="$1"
    if [[ $LOCAL_MODEL -eq 1 ]]; then
        cat <<EOF
Your context window is small (about 20k tokens and half of it is already used). Search with grep first and
read files in slices (offset/limit); never open a whole big file ($TASKS_FILE alone is 1500 lines).
This list REPLACES the "Session Start" list in AGENTS.md: do not read 01_MEMORY.md, README.md or all of TASKS.md.

Read first:
- SOURCE_OF_TRUTH/CONVENTIONS.md   (C++20 style, naming, tests)
EOF
        if [[ -f "SOURCE_OF_TRUTH/plans/local/$id.md" ]]; then
            echo "- SOURCE_OF_TRUTH/plans/local/$id.md   (your brief: steps, signatures, tests, gotchas — all you need)"
        else
            echo "- the spec section of $id: grep -n '$id' SOURCE_OF_TRUTH/plans/*.md, then read only that section"
        fi
        echo "- the Java files named in the task (only the line ranges given) and the C++ files you touch"
        echo "To update $TASKS_FILE use one targeted edit of the $id block (find it with grep -n '$id |'); change nothing else in it."
    else
        cat <<EOF
Read first (and nothing else from SOURCE_OF_TRUTH unless the task says so):
- SOURCE_OF_TRUTH/01_MEMORY.md     (architecture, gotchas)
- SOURCE_OF_TRUTH/CONVENTIONS.md   (C++20 style, naming, tests)
- the "Rules for every task" section at the top of $TASKS_FILE
- the Java files named in the task and the C++ files you touch
EOF
    fi
}

build_prompt() {
    local id="$1" attempt="$2" failf="$3"
    cat <<EOF
You are continuing the Freerouting Java -> C++20 migration (repo: $PWD).
The Java source in src/**/*.md (next to each C++ file; Java path -> .md: SOURCE_OF_TRUTH/JAVA_SOURCE_MAP.tsv) is the source of truth. Goal: headless DSN -> route -> SES parity.

YOUR TASK FOR THIS SESSION IS EXACTLY ONE TASK: $id. Do not work on any other task.

$(read_first_block "$id")

The task (verbatim from $TASKS_FILE):
-----
$(task_block "$id")
-----

Workflow:
1. Read the Java code, then the existing C++ code. Port faithfully; keep Java quirks.
2. New classes: .h + .cpp + _test.cpp; add sources to src/<module>/CMakeLists.txt and the test to tests/CMakeLists.txt.
3. Build:  cmake --build build -j$JOBS
4. Test:   ctest --test-dir build -j$JOBS --output-on-failure
5. Fix until green. Never delete, skip or weaken existing tests.
6. Update $TASKS_FILE for $id: [x] + "- result:" line when done; [~] + "- progress:" line if partially
   done; split into ${id}a/${id}b if too big; [!] + "- blocked:" line if impossible. Add a short note to
   docs/migration/MIGRATION_<module>.md.
7. Do NOT run git commit / git reset / git checkout. The loop script commits after verifying the build.
EOF
    if [[ $IN_WORKER -eq 1 ]]; then
        cat <<EOF
8. You are one of $WORKERS agents working in parallel, each in its own git worktree of this repository.
   Work only in $PWD (its build directory is ./build). Change only what $id needs, and in $TASKS_FILE
   edit only the block of $id (plus any split parts or new tasks you add). Other agents' changes are merged
   after yours, so do not reformat or reorder files.
EOF
    fi
    if [[ "$attempt" -gt 1 && -s "$failf" ]]; then
        cat <<EOF

IMPORTANT — RETRY $attempt/$MAX_ATTEMPTS: the previous session left the working tree in a state that
FAILS the gate. Your work so far is still in the working tree. Fix these failures first:
-----
$(cat "$failf")
-----
EOF
    fi
}

# ------------------------------------------------------------
# Model backend health (FreeLLMAPI local router)
# ------------------------------------------------------------

# For freellmapi/* models: make sure the local router answers; otherwise use the
# fallback model (if any) or wait for it to come back.
check_model_backend() {
    if [[ "$MODEL" == localllm/* ]]; then   # local Ollama: start it if it is down (it dies with the WSL VM)
        "$PROJECT_DIR/tools/local_llm/local_llm.sh" ensure || die "local LLM server unavailable (tools/local_llm/local_llm.sh status)"
        return 0
    fi
    [[ "$MODEL" == freellmapi/* ]] || return 0
    local waited=0
    until curl -sf -m 5 -o /dev/null "$FREELLMAPI_URL/v1/models" \
            -H "Authorization: Bearer ${FREELLMAPI_API_KEY:-}"; do
        if [[ -n "$FALLBACK_MODEL" && "$FALLBACK_MODEL" != freellmapi/* ]]; then
            log "FreeLLMAPI not reachable at $FREELLMAPI_URL — using fallback $FALLBACK_MODEL"
            MODEL="$FALLBACK_MODEL"; return 0
        fi
        [[ $waited -ge 600 ]] && die "FreeLLMAPI not reachable at $FREELLMAPI_URL (start it: ~/freellmapi, npm start -w server)"
        log "FreeLLMAPI not reachable at $FREELLMAPI_URL — retrying in 30s"
        sleep 30; waited=$((waited + 30))
    done
}

# ------------------------------------------------------------
# Agent sessions, with provider-error backoff
# ------------------------------------------------------------

CLAUDE_FILTER="$LOG_DIR/.claude_stream_filter.py"

# Turns `claude -p --output-format stream-json` events into one readable line per step. Lines the agent
# wrote ([text], [tool], [tool error], [final]) are excluded from the provider-error/misconfig checks.
write_claude_filter() {
    cat > "$CLAUDE_FILTER" <<'PY'
import json, sys

def short(value, limit=300):
    text = " ".join(str(value).split())
    return text if len(text) <= limit else text[:limit] + " ..."

def describe(tool_input):
    if isinstance(tool_input, dict):
        for key in ("command", "file_path", "path", "pattern", "url", "description"):
            if key in tool_input:
                return short(tool_input[key], 240)
        return short(json.dumps(tool_input), 240)
    return short(tool_input, 240)

def out(text):
    print(text, flush=True)

for raw in sys.stdin:
    line = raw.rstrip("\n")
    try:
        event = json.loads(line)
    except ValueError:
        out(line)            # CLI messages (errors, limits) are plain text
        continue
    if not isinstance(event, dict):
        out(line)
        continue
    kind = event.get("type")
    if kind == "system":
        if event.get("subtype") == "init":
            out(f"[claude] session={event.get('session_id')} model={event.get('model')} "
                f"permission={event.get('permissionMode')} cwd={event.get('cwd')}")
        else:
            rest = {k: v for k, v in event.items() if k not in ("type", "subtype", "session_id", "uuid")}
            out(f"[system] {event.get('subtype')} {short(rest, 240)}")
    elif kind == "assistant":
        for part in (event.get("message") or {}).get("content") or []:
            if not isinstance(part, dict):
                continue
            if part.get("type") == "text" and str(part.get("text", "")).strip():
                out(f"[text] {short(part['text'])}")
            elif part.get("type") == "tool_use":
                out(f"[tool] {part.get('name')}: {describe(part.get('input'))}")
    elif kind == "user":
        content = (event.get("message") or {}).get("content")
        if isinstance(content, list):
            for part in content:
                if isinstance(part, dict) and part.get("type") == "tool_result" and part.get("is_error"):
                    out(f"[tool error] {short(part.get('content'), 240)}")
    elif kind == "result":
        seconds = round((event.get("duration_ms") or 0) / 1000)
        out(f"[result] subtype={event.get('subtype')} is_error={event.get('is_error')} "
            f"turns={event.get('num_turns')} duration_s={seconds} cost_usd={event.get('total_cost_usd')} "
            f"session={event.get('session_id')}")
        tag = "[result-error]" if event.get("is_error") else "[final]"
        for text_line in str(event.get("result") or "").splitlines() or [""]:
            out(f"{tag} {text_line}")
    elif kind == "rate_limit_event":
        info = event.get("rate_limit_info") or {}
        out(f"[rate-limit] status={info.get('status')} type={info.get('rateLimitType')} "
            f"utilization={info.get('utilization')} resets_at={info.get('resetsAt')}")
    elif kind != "stream_event":
        out(f"[event] {kind} {short(event, 200)}")
PY
}

# One `opencode run`; output appended to $3. Returns opencode's exit code.
run_opencode_session() {
    local id="$1" prompt="$2" logf="$3"
    local -a args=(run --title "migration $id")
    [[ -n "$MODEL" ]] && args+=(--model "$MODEL")
    # shellcheck disable=SC2206
    [[ -n "${OPENCODE_EXTRA_ARGS:-}" ]] && args+=(${OPENCODE_EXTRA_ARGS})
    timeout -k 60 "$((TIMEOUT_MIN * 60))" opencode "${args[@]}" "$prompt" 2>&1 | tee -a "$logf"
    return "${PIPESTATUS[0]}"
}

# One `claude -p` session in the current directory; output appended to $3. Returns claude's exit code.
# The prompt goes in on stdin: --allowedTools/--disallowedTools take a variable number of values and
# would swallow a positional prompt.
run_claude_session() {
    local id="$1" prompt="$2" logf="$3" name="$4"
    local -a args=(-p --output-format stream-json --verbose --effort "$EFFORT" --name "$name")
    [[ -n "$MODEL" ]] && args+=(--model "$MODEL")
    [[ -n "$FALLBACK_MODEL" ]] && args+=(--fallback-model "$FALLBACK_MODEL")
    [[ -n "$CLAUDE_BUDGET" ]] && args+=(--max-budget-usd "$CLAUDE_BUDGET")
    if [[ $CLAUDE_AUTO -eq 1 ]]; then
        args+=(--permission-mode bypassPermissions)
    else
        args+=(--permission-mode acceptEdits --allowedTools "$CLAUDE_ALLOWED_TOOLS")
    fi
    args+=(--disallowedTools "$CLAUDE_DENIED_TOOLS")
    # shellcheck disable=SC2206
    [[ -n "$CLAUDE_EXTRA_ARGS" ]] && args+=(${CLAUDE_EXTRA_ARGS})
    printf '%s\n' "$prompt" \
        | timeout -k 60 "$((TIMEOUT_MIN * 60))" claude "${args[@]}" 2>&1 \
        | python3 "$CLAUDE_FILTER" | tee -a "$logf"
    local -a status=("${PIPESTATUS[@]}")
    return "${status[1]}"
}

# One agent session for task $1 with backoff on provider errors. Returns the agent's exit code,
# or 99 when STOP appeared while waiting out a provider error.
run_agent() {
    local id="$1" prompt="$2" logf="$3" name="${4:-migration $1}"
    local retry=0 wait=60 rc start_lines new misconfig_re provider_re
    if [[ "$AGENT" == claude ]]; then
        misconfig_re="$CLAUDE_MISCONFIG_RE"; provider_re="$CLAUDE_PROVIDER_ERROR_RE"
    else
        misconfig_re="$OPENCODE_MISCONFIG_RE"; provider_re="$PROVIDER_ERROR_RE"
    fi

    while :; do
        # Health-check (and possibly switch MODEL to the fallback) BEFORE building the
        # argument list, otherwise the first call still names the unreachable model.
        [[ "$AGENT" == opencode ]] && check_model_backend
        start_lines=0
        [[ -f "$logf" ]] && start_lines=$(wc -l < "$logf")
        if [[ "$AGENT" == claude ]]; then
            run_claude_session "$id" "$prompt" "$logf" "$name"; rc=$?
        else
            run_opencode_session "$id" "$prompt" "$logf"; rc=$?
        fi
        [[ $rc -eq 124 ]] && log "$AGENT timed out after ${TIMEOUT_MIN} min (work so far is kept)"
        new="$(tail -n +"$((start_lines + 1))" "$logf" | grep -vE '^\[(text|tool|tool error|final)\] ')"

        # A CLI/config error means the script is misconfigured, not that the task failed.
        # Abort loudly instead of burning attempts and marking every task [!] blocked.
        if grep -qiE "$misconfig_re" <<< "$new"; then
            tail -5 <<< "$new" >&2
            die "$AGENT rejected the command line or is not logged in (check --model / --effort / extra args) — see $logf"
        fi

        # Claude Code retries API errors itself and logs them; a session that ended with a successful
        # result is not a provider failure even if such a retry shows up in its output.
        if [[ "$AGENT" == claude ]] && grep -q '^\[result\] .*is_error=False' <<< "$new"; then
            return "$rc"
        fi
        if tail -30 <<< "$new" | grep -qE "$provider_re"; then
            retry=$((retry + 1))
            [[ $retry -gt $MAX_PROVIDER_RETRIES ]] && die "Provider errors persist after $MAX_PROVIDER_RETRIES retries — see $logf"
            if [[ -n "$FALLBACK_MODEL" && "$MODEL" != "$FALLBACK_MODEL" && $retry -ge $FALLBACK_AFTER ]]; then
                log "Primary model ${MODEL:-default} keeps failing — switching to fallback $FALLBACK_MODEL for the rest of this run"
                MODEL="$FALLBACK_MODEL"; wait=60
                continue
            fi
            local pause="$wait" reset_at
            # Claude reports when a rejected usage limit resets: sleep until then instead of guessing.
            reset_at="$(grep -E '^\[rate-limit\] status=rejected' <<< "$new" | tail -1 | grep -oE 'resets_at=[0-9]+' | grep -oE '[0-9]+')"
            if [[ -n "$reset_at" ]]; then
                pause=$(( reset_at - $(date +%s) + 60 ))
                [[ $pause -lt 60 ]] && pause=60
                [[ $pause -gt $MAX_LIMIT_WAIT ]] && die "Claude usage limit reached; it resets at $(date -d "@$reset_at" '+%F %H:%M') — later than LOOP_MAX_LIMIT_WAIT=${MAX_LIMIT_WAIT}s. See $logf"
                log "Claude usage limit reached — waiting until $(date -d "@$reset_at" '+%F %H:%M') (retry $retry/$MAX_PROVIDER_RETRIES)"
            else
                log "Provider error / rate limit detected — waiting ${pause}s (retry $retry/$MAX_PROVIDER_RETRIES)"
                wait=$(( wait * 2 > 1800 ? 1800 : wait * 2 ))
            fi
            while [[ $pause -gt 0 ]]; do   # sleep in steps so STOP is noticed during long waits
                [[ -f "$STOP_FILE" ]] && { log "STOP file found"; return 99; }
                sleep $(( pause > 60 ? 60 : pause )); pause=$(( pause - 60 ))
            done
            continue
        fi
        return "$rc"
    done
}

# ------------------------------------------------------------
# Parallel mode (--workers N > 1)
# ------------------------------------------------------------
# The script stays the only writer of this checkout: workers run the agent and the gate in their own
# worktree and commit there (detached HEAD); the script cherry-picks the green commit here, merges
# TASKS.md per task block, union-merges the append-only notes, re-runs the gate when other work landed
# in between, and commits. A conflict or a red gate re-queues the task on top of the new HEAD.

PAR_DIR="$LOG_DIR/parallel"
MERGE_ATTRS="$PAR_DIR/merge.gitattributes"
MERGE_TASKS_PY="$PAR_DIR/merge_tasks.py"
declare -A SLOT_PID=() SLOT_TASK=() SLOT_BASE=() SLOT_STAMP=() SLOT_PATHS=() SLOT_TITLE=() INTEG_FAILS=()
DRAIN=0
FINAL_RC=0
consecutive_blocked=0

write_parallel_helpers() {
    mkdir -p "$PAR_DIR"
    # Files that tasks only append to: keep both sides instead of conflicting (the gate checks the result).
    cat > "$MERGE_ATTRS" <<'EOF'
docs/migration/*.md merge=union
SOURCE_OF_TRUTH/01_MEMORY.md merge=union
tests/CMakeLists.txt merge=union
src/**/CMakeLists.txt merge=union
EOF
    # merge_tasks.py BASE OURS THEIRS: OURS (this branch) with the task blocks THEIRS (the worker)
    # changed, added (splits/new tasks, placed after their predecessor) or removed.
    cat > "$MERGE_TASKS_PY" <<'PY'
import re, sys

TASK = re.compile(r"^- \[.\] (T\d+[a-z]?) \|")

def parse(path):
    with open(path, encoding="utf-8") as f:
        lines = f.read().split("\n")
    items, i = [], 0
    while i < len(lines):
        m = TASK.match(lines[i])
        if m:
            j = i + 1
            while j < len(lines) and lines[j].startswith("  "):
                j += 1
            items.append(["task", m.group(1), lines[i:j]])
            i = j
        else:
            items.append(["text", None, [lines[i]]])
            i += 1
    return items

def blocks(items):
    return {it[1]: it[2] for it in items if it[0] == "task"}

base, ours, theirs = (parse(p) for p in sys.argv[1:4])
B, T = blocks(base), blocks(theirs)
changed = {k for k, v in T.items() if B.get(k) != v}
removed = {k for k in B if k not in T}

result = [it for it in ours if not (it[0] == "task" and it[1] in removed)]
for it in result:
    if it[0] == "task" and it[1] in changed:
        it[2] = T[it[1]]
present = {it[1] for it in result if it[0] == "task"}
order = [it[1] for it in theirs if it[0] == "task"]
for idx, key in enumerate(order):
    if key in present or key not in changed:
        continue
    pos = len(result)
    for prev in reversed(order[:idx]):
        hits = [n for n, it in enumerate(result) if it[0] == "task" and it[1] == prev]
        if hits:
            pos = hits[0] + 1
            break
    result.insert(pos, ["task", key, T[key]])
    present.add(key)

def text_lines(items):
    return [it[2][0] for it in items if it[0] == "text"]

if text_lines(base) != text_lines(theirs):
    sys.stderr.write("merge_tasks: the worker changed non-task lines; those changes were not merged\n")
sys.stdout.write("\n".join(line for it in result for line in it[2]))
PY
}

worktree_dir() { echo "$WORKTREE_ROOT/w$1"; }

# Put worker N's worktree on commit $2 with a clean tree (its build/ directory is kept).
prepare_worktree() {
    local n="$1" base="$2" wt
    wt="$(worktree_dir "$n")"
    if [[ ! -e "$wt/.git" ]]; then
        mkdir -p "$WORKTREE_ROOT"
        git worktree prune
        git worktree add -q --detach "$wt" "$base"
    else
        git -C "$wt" reset -q --hard "$base" && git -C "$wt" clean -fdq
    fi
}

# Source paths a task names (src/... and tools/...), as path stems without extensions.
task_paths() {
    task_block "$1" | grep -oE '(src|tools)/[A-Za-z0-9_./-]+' | sed -E 's#[./]+$##; s#\.[A-Za-z_]+$##' | sort -u
}

paths_overlap() {   # $1, $2: newline-separated path stems
    local a b
    while IFS= read -r a; do
        [[ -z "$a" ]] && continue
        while IFS= read -r b; do
            [[ -z "$b" ]] && continue
            [[ "$a" == "$b" || "$b" == "$a"/* || "$a" == "$b"/* ]] && return 0
        done <<< "$2"
    done <<< "$1"
    return 1
}

# First eligible task that no worker is on and (with LOOP_AVOID_OVERLAP=1) that names none of the
# source files a running task names.
pick_parallel_task() {
    local cand s cand_paths busy=" ${SLOT_TASK[*]} " clash
    for cand in $(eligible_tasks); do
        [[ "$busy" == *" $cand "* ]] && continue
        [[ -n "$TAG" ]] && ! task_has_tag "$cand" "$TAG" && continue
        if [[ $AVOID_OVERLAP -eq 1 && ${#SLOT_TASK[@]} -gt 0 ]]; then
            cand_paths="$(task_paths "$cand")"
            clash=0
            if [[ -n "$cand_paths" ]]; then
                for s in "${!SLOT_TASK[@]}"; do
                    paths_overlap "$cand_paths" "${SLOT_PATHS[$s]}" && { clash=1; break; }
                done
            fi
            [[ $clash -eq 1 ]] && continue
        fi
        echo "$cand"
        return 0
    done
}

# Background job: all attempts of task $2 in worktree $1. Leaves "$PAR_DIR/<task>.status":
# "green <commit>", "failed" (gate red after all attempts), "nochange", "stopped" or "error <what>".
worker_main() {
    local n="$1" task="$2" stamp="$3" wt status_file
    wt="$(worktree_dir "$n")"
    status_file="$PAR_DIR/$task.status"
    cd "$wt" || { echo "error cannot cd to $wt" > "$status_file"; return; }
    IN_WORKER=1
    JOBS="$WORKER_JOBS"
    if command -v ccache >/dev/null; then
        CONFIGURE_EXTRA=(-DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
        export CCACHE_BASEDIR="$wt"   # relative paths, so the worktrees share cache hits
    fi
    ensure_configured || { echo "error configure failed in $wt" > "$status_file"; return; }
    if [[ ! -x "$BUILD_DIR/freerouting" ]]; then
        log "w$n: first build of this worktree (-j$JOBS)"
        cmake --build "$BUILD_DIR" -j"$JOBS" > "$LOG_DIR/$stamp-$task-w$n-warmup.log" 2>&1 \
            || log "w$n: warm-up build failed; the agent will see the errors"
    fi

    local fail_file="$LOG_DIR/$stamp-$task-w$n.fail" green=0 any_change=0 attempt logf rc
    for ((attempt = 1; attempt <= MAX_ATTEMPTS; attempt++)); do
        logf="$LOG_DIR/$stamp-$task-w$n-try$attempt.log"
        log "w$n $task: attempt $attempt/$MAX_ATTEMPTS — log: $logf"
        run_agent "$task" "$(build_prompt "$task" "$attempt" "$fail_file")" "$logf" "migration $task (w$n)"
        rc=$?
        [[ $rc -eq 99 ]] && { echo "stopped" > "$status_file"; return; }
        if ! tree_changed; then
            log "w$n $task: session produced no changes."
            echo "The previous session made no changes to the repository. Make progress on the task." > "$fail_file"
            continue
        fi
        any_change=1
        if run_gate "$logf" "$fail_file"; then green=1; break; fi
        log "w$n $task: gate FAILED:"; head -15 "$fail_file"
    done
    rm -f "$fail_file"

    if [[ $green -eq 1 ]]; then
        stage_commit_paths
        if git diff --cached --quiet; then echo "nochange" > "$status_file"; return; fi
        git commit -q -m "loop($task): worker w$n" || { echo "error git commit failed in $wt" > "$status_file"; return; }
        echo "green $(git rev-parse HEAD)" > "$status_file"
    elif [[ $any_change -eq 0 ]]; then
        echo "nochange" > "$status_file"
    else
        echo "failed" > "$status_file"
    fi
}

abort_integration() {
    git cherry-pick --quit 2>/dev/null
    git reset -q --hard HEAD
    rm -f "$TASKS_FILE.merged"
}

# Cherry-pick worker commit $2 (task $1, worker base $3, slot $4) onto this branch and commit it.
integrate_task() {
    local task="$1" commit="$2" base="$3" n="$4" conflicted outcome msg title logf
    git update-ref "refs/loop/$task" "$commit"   # keep the worker's result reachable for inspection
    if ! git -c core.attributesFile="$MERGE_ATTRS" cherry-pick --no-commit "$commit" > "$PAR_DIR/$task.pick" 2>&1; then
        conflicted="$(git diff --name-only --diff-filter=U)"
        if [[ "$conflicted" == "$TASKS_FILE" ]] &&
           python3 "$MERGE_TASKS_PY" <(git show "$commit^:$TASKS_FILE") <(git show "HEAD:$TASKS_FILE") \
                   <(git show "$commit:$TASKS_FILE") > "$TASKS_FILE.merged"; then
            mv "$TASKS_FILE.merged" "$TASKS_FILE"
            git add "$TASKS_FILE"
            log "$task: merged $TASKS_FILE per task block"
        else
            log "$task: cannot integrate — conflicts in: $(echo ${conflicted:-"(see $PAR_DIR/$task.pick)"})"
            abort_integration
            return 1
        fi
    fi
    if [[ "$(git rev-parse HEAD)" != "$base" ]]; then
        logf="$LOG_DIR/${SLOT_STAMP[$n]}-$task-integrate.log"
        log "$task: other work landed meanwhile — re-running the gate on the merge ($logf)"
        if ! run_gate "$logf" "$PAR_DIR/$task.integrate.fail"; then
            log "$task: gate failed on the merge:"; head -15 "$PAR_DIR/$task.integrate.fail"
            abort_integration
            return 1
        fi
    fi
    if git diff --cached --quiet; then
        log "$task: nothing left to commit after the merge"
        return 0
    fi
    outcome="$(task_outcome "$task")"
    title="${SLOT_TITLE[$n]}"   # taken at launch: a split task has no line of its own any more
    case "$outcome" in
        done|split-done) msg="$title"; consecutive_blocked=0 ;;
        partial|split-partial|todo) msg="partial — $title"; consecutive_blocked=0 ;;
        blocked) msg="blocked — $title"; consecutive_blocked=$((consecutive_blocked + 1)) ;;
        *) msg="$task (task line removed?)" ;;
    esac
    git commit -q -m "migration($task): $msg

Automated by loop_migration.sh ($AGENT_DESC, worker w$n)." || die "git commit failed"
    log "w$n $task → $outcome, committed $(git log --oneline -1 | cut -c1-90)"
}

block_and_commit() {   # $1 task, $2 reason for the "- blocked:" line, $3 commit subject suffix
    mark_blocked "$1" "$2"
    git add "$TASKS_FILE"
    git commit -q -m "migration($1): blocked — $3

Automated by loop_migration.sh ($AGENT_DESC)." || die "git commit failed"
    consecutive_blocked=$((consecutive_blocked + 1))
    log "$1 marked [!] blocked: $2"
}

handle_worker_exit() {
    local n="$1" task="${SLOT_TASK[$1]}" stamp="${SLOT_STAMP[$1]}" status
    status="$(cat "$PAR_DIR/$task.status" 2>/dev/null || echo died)"
    rm -f "$PAR_DIR/$task.status"
    case "$status" in
        green\ *)
            if ! integrate_task "$task" "${status#green }" "${SLOT_BASE[$n]}" "$n"; then
                INTEG_FAILS[$task]=$(( ${INTEG_FAILS[$task]:-0} + 1 ))
                if [[ ${INTEG_FAILS[$task]} -ge $MAX_INTEGRATION_FAILS ]]; then
                    block_and_commit "$task" "green in its worktree but could not be merged ${INTEG_FAILS[$task]}x (conflicts or red gate with parallel work); result kept in refs/loop/$task" \
                        "could not be merged with parallel work"
                else
                    log "$task: re-queued on top of the new HEAD (result kept in refs/loop/$task)"
                fi
            fi ;;
        failed)
            block_and_commit "$task" "gate failed after $MAX_ATTEMPTS attempts on $stamp (logs: .migration-logs/$stamp-$task-w$n-try*.log)" \
                "gate failed after $MAX_ATTEMPTS attempts" ;;
        nochange)
            # Same rule as the sequential loop: says nothing about the task, stop for a human.
            log "$task: no attempt produced any change — leaving it as is; no new tasks (model/provider problem?)"
            DRAIN=1; FINAL_RC=4 ;;
        stopped)
            log "$task: stopped while waiting out provider errors"; DRAIN=1 ;;
        *)
            log "w$n $task: worker ended without a result ($status) — last lines of $LOG_DIR/$stamp-$task-w$n.console:"
            tail -5 "$LOG_DIR/$stamp-$task-w$n.console" 2>/dev/null
            DRAIN=1; FINAL_RC=1 ;;
    esac
    unset 'SLOT_PID[$n]' 'SLOT_TASK[$n]' 'SLOT_BASE[$n]' 'SLOT_STAMP[$n]' 'SLOT_PATHS[$n]' 'SLOT_TITLE[$n]'
    if [[ $consecutive_blocked -ge $MAX_CONSECUTIVE_BLOCKED && $DRAIN -eq 0 ]]; then
        log "$consecutive_blocked tasks blocked in a row — no new tasks, stopping for human review."
        DRAIN=1; FINAL_RC=3
    fi
}

kill_tree() {
    local child
    for child in $(pgrep -P "$1" 2>/dev/null); do kill_tree "$child"; done
    kill -TERM "$1" 2>/dev/null
}

on_interrupt() {
    trap - INT TERM
    log "Interrupted — stopping ${#SLOT_PID[@]} worker(s); worktrees are reset on the next run"
    local p
    for p in "${SLOT_PID[@]}"; do kill_tree "$p"; done
    wait 2>/dev/null
    exit 130
}

free_slot() {
    local n
    for ((n = 1; n <= WORKERS; n++)); do
        [[ -z "${SLOT_PID[$n]:-}" ]] && { echo "$n"; return; }
    done
}

run_parallel() {
    local launched=0 n task base stamp done_pid
    write_parallel_helpers
    trap on_interrupt INT TERM
    log "Parallel mode: $WORKERS workers ($AGENT_DESC), -j$WORKER_JOBS each, worktrees in $WORKTREE_ROOT"

    while :; do
        if [[ -f "$STOP_FILE" && $DRAIN -eq 0 ]]; then
            log "STOP file found — no new tasks; waiting for ${#SLOT_PID[@]} running task(s)"
            DRAIN=1
        fi
        while [[ $DRAIN -eq 0 && ${#SLOT_PID[@]} -lt $WORKERS && $launched -lt $MAX_ITERATIONS ]]; do
            if [[ -n "$FORCED_TASK" ]]; then
                task="$FORCED_TASK"; FORCED_TASK=""
                [[ -n "$(task_status "$task")" ]] || die "Task $task not found in $TASKS_FILE"
            else
                task="$(pick_parallel_task)"
            fi
            [[ -z "$task" ]] && break
            n="$(free_slot)"
            base="$(git rev-parse HEAD)"
            stamp="$(date '+%Y%m%d-%H%M%S')"
            prepare_worktree "$n" "$base" || die "Could not prepare worktree $(worktree_dir "$n")"
            rm -f "$PAR_DIR/$task.status"
            worker_main "$n" "$task" "$stamp" > "$LOG_DIR/$stamp-$task-w$n.console" 2>&1 &
            SLOT_PID[$n]=$!; SLOT_TASK[$n]="$task"; SLOT_BASE[$n]="$base"; SLOT_STAMP[$n]="$stamp"
            SLOT_PATHS[$n]="$(task_paths "$task")"; SLOT_TITLE[$n]="$(task_title "$task")"
            launched=$((launched + 1))
            log "w$n ▶ $task: $(cut -c1-80 <<< "${SLOT_TITLE[$n]}")  (console: .migration-logs/$stamp-$task-w$n.console)"
        done

        [[ ${#SLOT_PID[@]} -eq 0 ]] && break
        done_pid=""
        wait -n -p done_pid "${SLOT_PID[@]}"
        [[ -z "$done_pid" ]] && continue
        for n in "${!SLOT_PID[@]}"; do
            [[ "${SLOT_PID[$n]}" == "$done_pid" ]] && { handle_worker_exit "$n"; break; }
        done
        log "done=$(count_status x) partial=$(count_status '~') todo=$(count_status _) blocked=$(count_status '!') running=${#SLOT_PID[@]}"
    done

    trap - INT TERM
    [[ $FINAL_RC -ne 0 ]] && exit "$FINAL_RC"
    [[ -f "$STOP_FILE" ]] && { log "STOP file found — exiting (rm STOP to resume)"; exit 0; }
    if [[ $launched -ge $MAX_ITERATIONS ]]; then
        log "Reached MAX_ITERATIONS=$MAX_ITERATIONS. done=$(count_status x) todo=$(count_status _) blocked=$(count_status '!')"
        exit 1
    fi
    local blocked todo
    blocked=$(count_status '!'); todo=$(( $(count_status _) + $(count_status '~') ))
    [[ $todo -eq 0 && $blocked -eq 0 ]] && { log "All tasks in $TASKS_FILE are done."; exit 0; }
    log "No eligible task: $todo todo/partial waiting on deps, $blocked blocked. Resolve the blocked tasks."
    exit 2
}

# ------------------------------------------------------------
# Main loop
# ------------------------------------------------------------

[[ -f "$TASKS_FILE" ]] || die "$TASKS_FILE not found"
mkdir -p "$LOG_DIR"

if [[ $DRY_RUN -eq 1 ]]; then
    echo "Agent: $AGENT_DESC · workers: $WORKERS · -j$( [[ $WORKERS -gt 1 ]] && echo "$WORKER_JOBS" || echo "$JOBS") per build"
    echo "Tasks: done=$(count_status x) partial=$(count_status '~') todo=$(count_status _) blocked=$(count_status '!')"
    if [[ $WORKERS -gt 1 ]]; then
        # Simulate the first round of picks (no worktree is touched).
        for ((n = 1; n <= WORKERS; n++)); do
            if [[ -n "$FORCED_TASK" ]]; then id="$FORCED_TASK"; FORCED_TASK=""; else id="$(pick_parallel_task)"; fi
            [[ -z "$id" ]] && break
            SLOT_PID[$n]=0; SLOT_TASK[$n]="$id"; SLOT_PATHS[$n]="$(task_paths "$id")"
            echo "w$n would run: $id — $(task_title "$id")  [$(echo ${SLOT_PATHS[$n]:-no paths named})]"
        done
        [[ ${#SLOT_TASK[@]} -eq 0 ]] && { echo "No eligible task."; exit 0; }
        id="${SLOT_TASK[1]}"
        IN_WORKER=1; JOBS="$WORKER_JOBS"
        echo "================ PROMPT (w1, shown with this checkout's path) ================"
    else
        id="${FORCED_TASK:-$(pick_task)}"
        [[ -z "$id" ]] && { echo "No eligible task."; exit 0; }
        echo "Picked task: $id — $(task_title "$id")"
        echo "================ PROMPT ================"
    fi
    build_prompt "$id" 1 /dev/null
    exit 0
fi

command -v "$AGENT" >/dev/null || die "$AGENT not found in PATH"
[[ "$AGENT" == claude ]] && { command -v python3 >/dev/null || die "python3 is needed for --agent claude"; write_claude_filter; }

if [[ $WORKERS -gt 1 ]]; then
    # Parallel mode resets this checkout after a failed merge, so tracked changes are never allowed here.
    if [[ -n "$(git status --porcelain --untracked-files=no)" ]]; then
        git status --short --untracked-files=no | head -20
        die "Parallel mode integrates into this checkout: commit or stash the tracked changes first."
    fi
    command -v flock >/dev/null || die "flock not found (util-linux)"
    ensure_configured || die "Build configuration failed"   # used for the gate after a merge
    JOBS="$WORKER_JOBS"
    run_parallel
fi

if [[ $ALLOW_DIRTY -eq 0 && -n "$(git status --porcelain)" ]]; then
    git status --short | head -20
    die "Working tree is dirty. Commit/stash first, or pass --allow-dirty."
fi
ensure_configured || die "Build configuration failed"

for ((ITERATION = 1; ITERATION <= MAX_ITERATIONS; ITERATION++)); do
    [[ -f "$STOP_FILE" ]] && { log "STOP file found — exiting (rm STOP to resume)"; exit 0; }

    if [[ -n "$FORCED_TASK" ]]; then
        TASK="$FORCED_TASK"; FORCED_TASK=""
        [[ -n "$(task_status "$TASK")" ]] || die "Task $TASK not found in $TASKS_FILE"
    else
        TASK="$(pick_task)"
    fi
    if [[ -z "$TASK" ]]; then
        blocked=$(count_status '!'); todo=$(( $(count_status _) + $(count_status '~') ))
        if [[ $todo -eq 0 && $blocked -eq 0 ]]; then
            log "All tasks in $TASKS_FILE are done."; exit 0
        fi
        log "No eligible task: $todo todo/partial waiting on deps, $blocked blocked. Resolve the blocked tasks."
        exit 2
    fi

    TITLE="$(task_title "$TASK")"
    STAMP="$(date '+%Y%m%d-%H%M%S')"
    FAIL_FILE="$LOG_DIR/$STAMP-$TASK.fail"
    echo
    echo "============================================================"
    echo " Iteration $ITERATION/$MAX_ITERATIONS — $TASK: $TITLE"
    echo " done=$(count_status x) partial=$(count_status '~') todo=$(count_status _) blocked=$(count_status '!')"
    echo " agent: $AGENT_DESC"
    echo "============================================================"

    green=0
    any_change=0
    for ((ATTEMPT = 1; ATTEMPT <= MAX_ATTEMPTS; ATTEMPT++)); do
        LOG_FILE="$LOG_DIR/$STAMP-$TASK-try$ATTEMPT.log"
        log "Attempt $ATTEMPT/$MAX_ATTEMPTS — log: $LOG_FILE"
        run_agent "$TASK" "$(build_prompt "$TASK" "$ATTEMPT" "$FAIL_FILE")" "$LOG_FILE"
        [[ $? -eq 99 ]] && exit 0

        if ! tree_changed; then
            log "Session produced no changes."
            echo "The previous session made no changes to the repository. Make progress on the task." > "$FAIL_FILE"
            continue
        fi
        any_change=1
        if run_gate "$LOG_FILE" "$FAIL_FILE"; then green=1; break; fi
        log "Gate FAILED:"; head -15 "$FAIL_FILE"
    done

    if [[ $green -eq 1 ]]; then
        outcome="$(task_outcome "$TASK")"
        case "$outcome" in
            done|split-done) commit_task "$TASK" "$TITLE"; consecutive_blocked=0 ;;
            partial|split-partial|todo) commit_task "$TASK" "partial — $TITLE"; consecutive_blocked=0 ;;
            blocked) commit_task "$TASK" "blocked — $TITLE"; consecutive_blocked=$((consecutive_blocked + 1)) ;;
            missing) log "WARNING: $TASK vanished from $TASKS_FILE"; commit_task "$TASK" "$TITLE (task line removed?)" ;;
        esac
        log "$TASK outcome: $outcome"
    elif [[ $any_change -eq 0 ]]; then
        # The model never changed anything (provider outage, empty answers): that says nothing about the
        # task, so leave its status alone instead of marking it [!] blocked, and stop for a human.
        rm -f "$FAIL_FILE"
        log "$TASK: no attempt produced any change — leaving the task as is and stopping (model/provider problem?)."
        exit 4
    else
        rollback
        mark_blocked "$TASK" "gate failed after $MAX_ATTEMPTS attempts on $STAMP (logs: .migration-logs/$STAMP-$TASK-try*.log)"
        commit_task "$TASK" "blocked — gate failed after $MAX_ATTEMPTS attempts"
        consecutive_blocked=$((consecutive_blocked + 1))
    fi
    rm -f "$FAIL_FILE"

    if [[ $consecutive_blocked -ge $MAX_CONSECUTIVE_BLOCKED ]]; then
        log "$consecutive_blocked tasks blocked in a row — stopping for human review."
        exit 3
    fi
    sleep 2
done

log "Reached MAX_ITERATIONS=$MAX_ITERATIONS. done=$(count_status x) todo=$(count_status _) blocked=$(count_status '!')"
exit 1
