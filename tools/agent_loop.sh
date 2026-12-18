#!/usr/bin/env bash
# ============================================================
# Migration loop with two coding agents: Claude Code (`claude -p`) and opencode (`opencode run`).
#
# Each round runs ./loop_migration.sh for exactly one task (--max 1) with one of the agents; that script
# picks the task from SOURCE_OF_TRUTH/TASKS.md, runs the agent, gates the result (build + ctest) and
# commits it. This wrapper decides which agent runs next:
#   MODE=alternate  (default) the agents take turns, one task each, in the order of AGENTS
#   MODE=fallback   the first agent in AGENTS works until it is at its usage/rate limit, then the next
# An agent at its limit rests (until the reset time its CLI reports, else COOLDOWN seconds) and the other
# one takes over; when every agent rests the loop sleeps until the first is back (WHEN_LIMITED=wait,
# default) or stops (WHEN_LIMITED=stop). After a round that committed, the loop runs
# tools/export_router.sh and pushes the branch to its upstream (plain push, never forced; PUSH=0: never).
#
#   tools/agent_loop.sh                    # run until TASKS.md has no eligible task
#   tools/agent_loop.sh status             # task counts, the agents' rest times, the last rounds
#   AGENTS="opencode claude" MODE=fallback tools/agent_loop.sh
#   MAX_ROUNDS=10 tools/agent_loop.sh      # at most 10 tasks
#   touch STOP                             # stop after the current task (rm STOP to resume)
#
# Settings (environment):
#   AGENTS="claude opencode"   order of the turns and of the fallback
#   CLAUDE_MODEL=  CLAUDE_EFFORT=low   passed to loop_migration.sh --model/--effort for claude
#   OPENCODE_MODEL=            passed as --model for opencode (default: loop_migration.sh's default)
#   AUTO=1                     pass --auto (opencode --auto, claude bypassPermissions); 0: claude acceptEdits
#   MAX_ROUNDS=50  COOLDOWN=1800  WHEN_LIMITED=wait  PUSH=1
#   LIMIT_WAIT=900             a Claude usage limit that resets later than this hands the task over
#   LOOP_ARGS="..."            more loop_migration.sh flags for every round (e.g. "--attempts 2")
#
# The loop refuses to start with staged changes or uncommitted edits to tracked files (mode-only changes
# from /mnt/d are ignored): loop_migration.sh commits the whole index and rolls failures back with
# `git reset --hard`. Git runs with core.fileMode=false (environment only, the git config is untouched).
# Without a configured git identity the commits get the author of the last commit.
# State and logs (git-ignored): .migration-logs/agent_loop/ — loop.log, rest.<agent>, round logs.
# ============================================================
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT" || exit 1
STATE="$ROOT/.migration-logs/agent_loop"
STOP_FILE="$ROOT/STOP"
mkdir -p "$STATE"

read -r -a AGENTS <<< "${AGENTS:-claude opencode}"
MODE="${MODE:-alternate}"
MAX_ROUNDS="${MAX_ROUNDS:-50}"
COOLDOWN="${COOLDOWN:-1800}"
WHEN_LIMITED="${WHEN_LIMITED:-wait}"
PUSH="${PUSH:-1}"
AUTO="${AUTO:-1}"
LIMIT_WAIT="${LIMIT_WAIT:-900}"
CLAUDE_EFFORT="${CLAUDE_EFFORT:-low}"
read -r -a EXTRA <<< "${LOOP_ARGS:-}"

# Usage/rate limits as loop_migration.sh reports them when it gives up on an agent.
LIMIT_RE='usage limit reached|[0-9]+-hour limit reached|[Ww]eekly limit reached|Provider errors persist|hit your (usage )?limit|Credit balance is too low|insufficient_quota|Insufficient wallet balance|Payment Required'

command -v opencode >/dev/null || PATH="$HOME/.opencode/bin:$PATH"
command -v claude >/dev/null || PATH="$HOME/.local/bin:$PATH"
export PATH
# git: ignore the mode bits /mnt/d reports for every file (environment only, no config change).
export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=core.fileMode GIT_CONFIG_VALUE_0=false
if [[ -z "$(git config user.name)" || -z "$(git config user.email)" ]]; then
    export GIT_AUTHOR_NAME="${GIT_AUTHOR_NAME:-$(git log -1 --format=%an)}"
    export GIT_AUTHOR_EMAIL="${GIT_AUTHOR_EMAIL:-$(git log -1 --format=%ae)}"
    export GIT_COMMITTER_NAME="${GIT_COMMITTER_NAME:-$GIT_AUTHOR_NAME}"
    export GIT_COMMITTER_EMAIL="${GIT_COMMITTER_EMAIL:-$GIT_AUTHOR_EMAIL}"
fi

log() { echo "[$(date '+%F %T')] $*" | tee -a "$STATE/loop.log"; }
rest_until() { cat "$STATE/rest.$1" 2>/dev/null || echo 0; }
count() { grep -cE "^- \[$1\] T[0-9]" SOURCE_OF_TRUTH/TASKS.md; }

if [[ "${1:-}" == status ]]; then
    echo "tasks: done=$(count x) partial=$(count '~') todo=$(count ' ') blocked=$(count '!')"
    for a in "${AGENTS[@]}"; do
        t=$(rest_until "$a")
        if [[ $t -gt $(date +%s) ]]; then echo "$a: resting until $(date -d "@$t" '+%F %H:%M')"; else echo "$a: ready"; fi
    done
    [[ -f "$STATE/loop.log" ]] && { echo "--- last rounds"; tail -15 "$STATE/loop.log"; }
    exit 0
fi

for a in "${AGENTS[@]}"; do
    case "$a" in
        claude|opencode) command -v "$a" >/dev/null || { echo "$a not found in PATH" >&2; exit 1; } ;;
        *) echo "unknown agent '$a' (claude or opencode)" >&2; exit 64 ;;
    esac
done
[[ "$MODE" == alternate || "$MODE" == fallback ]] || { echo "MODE must be alternate or fallback" >&2; exit 64; }

exec 9>"$STATE/lock"
flock -n 9 || { echo "another agent loop is running ($STATE/lock)" >&2; exit 1; }

if [[ -n "$(git diff --cached --name-only)" ]]; then
    echo "Staged changes (loop_migration.sh commits the whole index):" >&2
    git diff --cached --name-only | sed 's/^/  /' >&2
    echo "Commit or unstage them first (git restore --staged <file>)." >&2
    exit 1
fi
if [[ -n "$(git status --porcelain --untracked-files=no)" ]]; then
    echo "Uncommitted changes to tracked files (a failed task is rolled back with git reset --hard):" >&2
    git status --short --untracked-files=no | head -20 >&2
    exit 1
fi

agent_args() {   # the loop_migration.sh flags for agent $1
    local -a args=(--agent "$1" --max 1 --allow-dirty)
    [[ "$AUTO" == 1 ]] && args+=(--auto)
    if [[ "$1" == claude ]]; then
        args+=(--effort "$CLAUDE_EFFORT")
        [[ -n "${CLAUDE_MODEL:-}" ]] && args+=(--model "$CLAUDE_MODEL")
    elif [[ -n "${OPENCODE_MODEL:-}" ]]; then
        args+=(--model "$OPENCODE_MODEL")
    fi
    printf '%s\n' "${args[@]}" "${EXTRA[@]}"
}

# The next agent that is not resting: in alternate mode the one after the agent of the last round, in
# fallback mode the first in AGENTS. Empty when every agent rests.
next_agent() {
    local last="$1" n=${#AGENTS[@]} start=0 i a
    if [[ "$MODE" == alternate && -n "$last" ]]; then
        for i in "${!AGENTS[@]}"; do [[ "${AGENTS[$i]}" == "$last" ]] && start=$(( (i + 1) % n )); done
    fi
    for ((i = 0; i < n; i++)); do
        a="${AGENTS[$(( (start + i) % n ))]}"
        [[ $(rest_until "$a") -le $(date +%s) ]] && { echo "$a"; return; }
    done
}

# An agent at its limit rests until the reset time in its output, else COOLDOWN seconds.
rest_agent() {
    local agent="$1" out="$2" until reset
    reset="$(grep -oE 'resets at [0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2}' "$out" | tail -1 | cut -c11-)"
    if [[ -n "$reset" ]]; then until=$(( $(date -d "$reset" +%s) + 60 )); else until=$(( $(date +%s) + COOLDOWN )); fi
    echo "$until" > "$STATE/rest.$agent"
    log "$agent is at its limit — resting until $(date -d "@$until" '+%F %H:%M')"
}

after_commit() {
    local before="$1"
    [[ "$(git rev-parse HEAD)" == "$before" ]] && return
    log "committed: $(git log --oneline -1)"
    if [[ -x tools/export_router.sh ]]; then
        EXPORT_TRAILER="${EXPORT_TRAILER:-}" tools/export_router.sh >> "$STATE/loop.log" 2>&1 \
            || log "WARNING: tools/export_router.sh failed (see loop.log)"
    fi
    if [[ "$PUSH" == 1 ]]; then
        if git rev-parse --abbrev-ref --symbolic-full-name '@{u}' >/dev/null 2>&1; then
            git push -q >> "$STATE/loop.log" 2>&1 && log "pushed $(git rev-parse --abbrev-ref HEAD)" \
                || log "WARNING: git push failed (see loop.log); the loop goes on"
        else
            log "WARNING: the branch has no upstream; not pushed"
        fi
    fi
}

last=""
trap 'log "interrupted"; exit 130' INT TERM
for ((round = 1; round <= MAX_ROUNDS; round++)); do
    [[ -f "$STOP_FILE" ]] && { log "STOP file found — exiting (rm STOP to resume)"; exit 0; }
    agent="$(next_agent "$last")"
    if [[ -z "$agent" ]]; then
        [[ "$WHEN_LIMITED" == stop ]] && { log "every agent is at its limit — stopping"; exit 5; }
        wake=$(for a in "${AGENTS[@]}"; do rest_until "$a"; done | sort -n | head -1)
        log "every agent is at its limit — sleeping until $(date -d "@$wake" '+%F %H:%M')"
        while [[ $(date +%s) -lt $wake ]]; do
            [[ -f "$STOP_FILE" ]] && { log "STOP file found — exiting"; exit 0; }
            sleep 60
        done
        round=$((round - 1)); continue
    fi

    out="$STATE/$(date '+%Y%m%d-%H%M%S')-round$round-$agent.log"
    mapfile -t args < <(agent_args "$agent")
    log "round $round/$MAX_ROUNDS: $agent (./loop_migration.sh ${args[*]}) — log: $out"
    before="$(git rev-parse HEAD)"
    LOOP_MAX_LIMIT_WAIT="$LIMIT_WAIT" ./loop_migration.sh "${args[@]}" 2>&1 | tee "$out"
    rc=${PIPESTATUS[0]}
    after_commit "$before"
    last="$agent"

    case $rc in
        0)  log "loop_migration.sh: all tasks done or STOP — exiting"; exit 0 ;;
        1)  if grep -qE "$LIMIT_RE" "$out"; then
                rest_agent "$agent" "$out"
                [[ -n "$(git status --porcelain --untracked-files=no)" ]] \
                    && log "the limited session left uncommitted work; the next agent continues from it"
            elif ! grep -q 'Reached MAX_ITERATIONS' "$out"; then
                log "loop_migration.sh failed (exit 1) — stopping; see $out"; exit 1
            fi ;;
        2)  log "no eligible task (todo tasks wait on deps or blocked tasks) — exiting"; exit 2 ;;
        4)  log "$agent produced no change at all — treating it as at its limit"
            rest_agent "$agent" "$out" ;;
        130) log "interrupted"; exit 130 ;;
        *)  log "loop_migration.sh exit $rc — stopping; see $out"; exit "$rc" ;;
    esac
    if [[ $rc -ne 4 ]] && ! grep -qE "$LIMIT_RE" "$out" && [[ -n "$(git status --porcelain --untracked-files=no)" ]]; then
        log "uncommitted changes after the round — stopping for a human:"
        git status --short --untracked-files=no | head -10 | tee -a "$STATE/loop.log"
        exit 1
    fi
done
log "reached MAX_ROUNDS=$MAX_ROUNDS"
