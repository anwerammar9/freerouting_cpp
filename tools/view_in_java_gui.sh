#!/usr/bin/env bash
# Route a DSN board with the C++ freerouting binary and open the result in the Java Freerouting GUI.
#
# Usage: tools/view_in_java_gui.sh <board.dsn> [existing.ses] [-- extra C++ router args]
#   Without a .ses the board is routed first (output: build/gui_ses/<board>.ses).
#   FREEROUTING     C++ binary (default build/freerouting)
#   FREEROUTING_JAR Java GUI jar; needs a version whose '-de' accepts DSN + SES (2.5.x does)
#   GUI_SES_DIR     output directory (default build/gui_ses)
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BIN="${FREEROUTING:-$ROOT/build/freerouting}"
JAR="${FREEROUTING_JAR:-$HOME/projects/freerouting/scripts/benchmark/binaries/freerouting-current.jar}"
OUT_DIR="${GUI_SES_DIR:-$ROOT/build/gui_ses}"

if [[ $# -lt 1 ]]; then
  sed -n '2,8p' "$0"
  exit 1
fi

DSN="$(realpath "$1")"
shift
SES=""
if [[ $# -gt 0 && "$1" == *.ses ]]; then
  SES="$(realpath "$1")"
  shift
fi
[[ $# -gt 0 && "$1" == "--" ]] && shift

[[ -f "$JAR" ]] || { echo "Java jar not found: $JAR (set FREEROUTING_JAR)" >&2; exit 1; }

if [[ -z "$SES" ]]; then
  mkdir -p "$OUT_DIR"
  name="$(basename "$DSN" .dsn)"
  SES="$OUT_DIR/$name.ses"
  echo "Routing $name with the C++ router..."
  "$BIN" -de "$DSN" -do "$SES" -dl "$@" | grep -i "incomplete\|error" || true
fi

echo "Opening $(basename "$DSN") + $(basename "$SES") in the Java GUI"
exec java -jar "$JAR" -de "$DSN" "$SES"
