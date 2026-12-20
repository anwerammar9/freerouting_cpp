#!/usr/bin/env bash
# ============================================================
# Local LLM backend for the migration loop: Ollama in user space (no sudo), GPU through WSL CUDA.
#
# Usage: tools/local_llm/local_llm.sh <command>
#   install       download + sha256-verify + unpack Ollama into ~/.local/opt/ (override: OLLAMA_VERSION=vX.Y.Z)
#   start|stop|restart|status
#   ensure        start the server if it is down and wait until it answers (loop_migration.sh calls this)
#   models        pull the base models and create the fr-* variants (context size baked in)
#   unload        free the model's RAM/VRAM (the loop calls this before the build gate)
#   test [model]  one tool-call round trip: prints the call, prompt/generation tokens per second, GPU split
#   opencode ...  run opencode with the localllm provider (OPENCODE_CONFIG=opencode.local.json)
#
# Why these server settings (8 GB WSL RAM, 4 GB VRAM): one model at a time, no parallel requests, flash
# attention + q8_0 KV cache (halves the context memory), cloud features off (nothing leaves the machine).
# Edit MODELS below to change the models; run `models` again afterwards.
# ============================================================

set -u
set -o pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# Per-machine settings, e.g. keep the multi-GB model files off the WSL virtual disk (it never shrinks again):
#   LOCAL_LLM_MODELS_DIR=/mnt/d/projects/local-llm/ollama-models
#   LOCAL_LLM_CACHE_DIR=/mnt/d/projects/local-llm/cache
[[ -f "$HOME/.config/local_llm.env" ]] && source "$HOME/.config/local_llm.env"
OLLAMA_VERSION="${OLLAMA_VERSION:-v0.40.16}"
PREFIX="${LOCAL_LLM_PREFIX:-$HOME/.local/opt}"
BIN_LINK="$HOME/.local/bin/ollama"
HOST="${LOCAL_LLM_HOST:-127.0.0.1:11434}"
STATE_DIR="$HOME/.ollama"
PID_FILE="$STATE_DIR/serve.pid"
LOG_FILE="$STATE_DIR/serve.log"
CACHE_DIR="${LOCAL_LLM_CACHE_DIR:-$HOME/.cache/local_llm}"
MODELS_DIR="${LOCAL_LLM_MODELS_DIR:-$HOME/.ollama/models}"

# name | base model | context tokens | max new tokens
# The context is what the KV cache is sized for; bigger = more memory. opencode's own prompt + tool schemas
# take ~8-10k tokens of it, so below ~16k there is no room left to work.
MODELS=(
    "fr-qwen3-4b|qwen3:4b|20480|6144"
    "fr-ornith-9b|ornith:9b|16384|6144"
)

log() { echo "[local_llm] $*"; }
die() { echo "[local_llm] ERROR: $*" >&2; exit 1; }

have_ollama() { [[ -x "$BIN_LINK" ]] || command -v ollama >/dev/null; }
ollama_bin()  { [[ -x "$BIN_LINK" ]] && echo "$BIN_LINK" || command -v ollama; }
server_up()   { curl -sf -m 3 "http://$HOST/api/version" >/dev/null 2>&1; }

oll() { OLLAMA_HOST="$HOST" "$(ollama_bin)" "$@"; }

cmd_install() {
    local base="https://github.com/ollama/ollama/releases/download/$OLLAMA_VERSION"
    local archive="$CACHE_DIR/ollama-$OLLAMA_VERSION-linux-amd64.tar.zst" dest="$PREFIX/ollama-$OLLAMA_VERSION"
    [[ -x "$dest/bin/ollama" ]] && { log "already unpacked: $dest"; link_bin "$dest"; return 0; }
    mkdir -p "$CACHE_DIR" "$PREFIX" "$(dirname "$BIN_LINK")"
    log "downloading $base/ollama-linux-amd64.tar.zst (~1.5 GB, resumable)"
    curl -L --fail -C - -o "$archive" "$base/ollama-linux-amd64.tar.zst" || die "download failed"
    curl -sL --fail -o "$CACHE_DIR/sha256sum-$OLLAMA_VERSION.txt" "$base/sha256sum.txt" || die "checksum list download failed"
    local want got
    want="$(awk '$2 ~ /(^|\/)ollama-linux-amd64\.tar\.zst$/ {print $1}' "$CACHE_DIR/sha256sum-$OLLAMA_VERSION.txt")"
    got="$(sha256sum "$archive" | awk '{print $1}')"
    [[ -n "$want" && "$want" == "$got" ]] || die "sha256 mismatch for $archive (want '$want', got '$got') - delete it and retry"
    log "sha256 ok; unpacking to $dest"
    rm -rf "$dest.partial"; mkdir -p "$dest.partial"
    if command -v zstd >/dev/null; then
        tar --zstd -xf "$archive" -C "$dest.partial" || die "unpack failed"
    else   # Python >= 3.14 reads .zst in the standard library
        python3 -I - "$archive" "$dest.partial" <<'PY' || die "unpack failed (need zstd, or Python >= 3.14)"
import sys, tarfile
with tarfile.open(sys.argv[1], "r:zst") as t:
    t.extractall(sys.argv[2], filter="data")
PY
    fi
    [[ -x "$dest.partial/bin/ollama" ]] || die "archive has no bin/ollama"
    mv "$dest.partial" "$dest"
    link_bin "$dest"
}

link_bin() {
    ln -sfn "$1/bin/ollama" "$BIN_LINK"
    log "installed: $BIN_LINK -> $1/bin/ollama ($("$BIN_LINK" --version 2>&1 | tail -1))"
}

cmd_start() {
    have_ollama || die "ollama is not installed - run: $0 install"
    server_up && { log "server already running on $HOST"; return 0; }
    mkdir -p "$STATE_DIR"
    log "starting ollama serve on $HOST (log: $LOG_FILE)"
    OLLAMA_HOST="$HOST" OLLAMA_MODELS="$MODELS_DIR" \
    OLLAMA_KEEP_ALIVE="${OLLAMA_KEEP_ALIVE:-10m}" \
    OLLAMA_NUM_PARALLEL=1 OLLAMA_MAX_LOADED_MODELS=1 \
    OLLAMA_FLASH_ATTENTION=1 OLLAMA_KV_CACHE_TYPE="${OLLAMA_KV_CACHE_TYPE:-q8_0}" \
    OLLAMA_NO_CLOUD=1 \
        setsid nohup "$(ollama_bin)" serve >> "$LOG_FILE" 2>&1 < /dev/null &
    echo $! > "$PID_FILE"
    local i
    for i in $(seq 1 60); do server_up && { log "server is up"; return 0; }; sleep 1; done
    die "server did not answer within 60 s - see $LOG_FILE"
}

cmd_stop() {
    if [[ -f "$PID_FILE" ]] && kill -0 "$(cat "$PID_FILE")" 2>/dev/null; then
        kill "$(cat "$PID_FILE")" && log "stopped pid $(cat "$PID_FILE")"
        rm -f "$PID_FILE"
    else
        pkill -f 'ollama serve' && log "stopped (found by name)" || log "not running"
    fi
}

cmd_ensure() { server_up || cmd_start; }

cmd_unload() {
    server_up || return 0
    local m
    for m in $(oll ps 2>/dev/null | awk 'NR > 1 {print $1}'); do oll stop "$m" >/dev/null 2>&1; done
    return 0
}

cmd_models() {
    cmd_ensure
    local spec name base ctx predict mf
    for spec in "${MODELS[@]}"; do
        IFS='|' read -r name base ctx predict <<< "$spec"
        log "pulling $base"
        oll pull "$base" || die "pull $base failed"
        mf="$(mktemp)"
        printf 'FROM %s\nPARAMETER num_ctx %s\nPARAMETER num_predict %s\n' "$base" "$ctx" "$predict" > "$mf"
        oll create "$name" -f "$mf" || { rm -f "$mf"; die "create $name failed"; }
        rm -f "$mf"
    done
    oll list
}

cmd_status() {
    if server_up; then
        log "server: up on $HOST (version $(curl -s "http://$HOST/api/version"))"
        oll ps
    else
        log "server: down"
    fi
    nvidia-smi --query-gpu=name,memory.used,memory.total --format=csv,noheader 2>/dev/null | sed 's/^/[local_llm] gpu: /'
    free -h | awk 'NR == 2 {print "[local_llm] ram: " $3 " used / " $2 " total, " $7 " available"}'
}

cmd_test() {
    local model="${1:-${MODELS[0]%%|*}}"
    cmd_ensure
    log "tool-call round trip against $model (the first call loads the model: slow)"
    python3 -I - "$HOST" "$model" <<'PY'
import json, sys, time, urllib.request
host, model = sys.argv[1], sys.argv[2]
body = {
    "model": model, "stream": False, "options": {"temperature": 0},
    "messages": [{"role": "user", "content": "Read the file src/main.cpp using the tool."}],
    "tools": [{"type": "function", "function": {
        "name": "read_file", "description": "Read a text file",
        "parameters": {"type": "object", "properties": {"path": {"type": "string"}}, "required": ["path"]}}}],
}
req = urllib.request.Request(f"http://{host}/api/chat", json.dumps(body).encode(), {"Content-Type": "application/json"})
t0 = time.time()
r = json.load(urllib.request.urlopen(req, timeout=900))
calls = (r.get("message") or {}).get("tool_calls") or []
print(f"wall {time.time() - t0:.1f}s  load {r.get('load_duration', 0) / 1e9:.1f}s")
print("tool_calls:", json.dumps(calls))
pe, pd = r.get("prompt_eval_count", 0), r.get("prompt_eval_duration", 1)
ge, gd = r.get("eval_count", 0), r.get("eval_duration", 1)
print(f"prompt {pe} tok @ {pe / (pd / 1e9):.0f} tok/s   generation {ge} tok @ {ge / (gd / 1e9):.1f} tok/s")
sys.exit(0 if calls and calls[0]["function"]["name"] == "read_file" else 1)
PY
    local rc=$?
    oll ps
    [[ $rc -eq 0 ]] && log "OK: the model produced a valid tool call" || log "FAILED: no valid tool call"
    return $rc
}

cmd_opencode() { cmd_ensure; OPENCODE_CONFIG="$HERE/opencode.local.json" exec opencode "$@"; }

case "${1:-}" in
    install)  cmd_install ;;
    start)    cmd_start ;;
    stop)     cmd_stop ;;
    restart)  cmd_stop; sleep 1; cmd_start ;;
    status)   cmd_status ;;
    ensure)   cmd_ensure ;;
    unload)   cmd_unload ;;
    models)   cmd_models ;;
    test)     shift; cmd_test "$@" ;;
    opencode) shift; cmd_opencode "$@" ;;
    -h|--help|"") awk 'NR > 1 && /^set -u/ {exit} NR > 1' "$0" ;;
    *) die "unknown command '$1' (try --help)" ;;
esac
