#!/usr/bin/env bash
# Route one board with the Java jar plus a patched MazeSearchEngine that writes the same
# "MAZE_POP ..." TRACE record per popped expansion element as the C++ MazeSearchAlgo, and route
# it with the C++ binary. Then compare the two logs with tools/route_trace_diff.py.
#
# Usage: tools/java_ref/maze_trace.sh <board.dsn> <out_dir> [extra CLI args, e.g. -mp 1]
# Writes <out_dir>/java.log and <out_dir>/cpp.log (TRACE level, detailed logging on, -mt 1).
# Env: JAVA_SRC_TAR (backup of the Java source), FREEROUTING_JAR, JAVA25_HOME (defaults as in build.sh), FREEROUTING (C++ binary).
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
JAR="${FREEROUTING_JAR:-/home/anwer/.cache/freerouting-gradle-build/libs/freerouting-2.1.0-executable.jar}"
JDK="${JAVA25_HOME:-/home/anwer/.local/jdk-25.0.4.1+1}"
JAVA_SRC="${JAVA_SRC_TAR:-/home/anwer/.local/share/freerouting/java-2.1.0-src.tar.gz}"
BIN="${FREEROUTING:-$ROOT/build/freerouting}"

if [[ $# -lt 2 ]]; then
  echo "usage: $0 <board.dsn> <out_dir> [extra CLI args]" >&2
  exit 2
fi
DSN="$(realpath "$1")"
OUT="$(realpath -m "$2")"
shift 2
mkdir -p "$OUT/patch/src" "$OUT/patch/classes" "$OUT/user_data"

# The patched class comes from the backup of the 2.1.0 source the jar was built from.
SRC="$OUT/patch/src/MazeSearchEngine.java"
tar xzOf "$JAVA_SRC" java/app/freerouting/autoroute/maze/MazeSearchEngine.java >"$SRC"
python3 - "$SRC" <<'EOF'
import sys
path = sys.argv[1]
text = open(path).read()
anchor = """      int currentSectionNo = listElement.sectionNoOfDoor;
      currentDoorSection = listElement.door.getMazeSearchElement(currentSectionNo);
"""
if anchor not in text:
    sys.exit("maze_trace.sh: MazeSearchEngine pop loop not found, update the patch")
record = """      FRLogger.trace("MAZE_POP net=" + ctrl.netNumber + ", sv="
          + String.format(java.util.Locale.ROOT, "%.1f", listElement.sortingValue) + ", ev="
          + String.format(java.util.Locale.ROOT, "%.1f", listElement.expansionValue) + ", sec="
          + currentSectionNo + ", occ=" + currentDoorSection.isOccupied + ", door="
          + describeExpandable(listElement.door) + ", back="
          + describeExpandable(listElement.backtrackDoor));
"""
open(path, "w").write(text.replace(anchor, anchor + record, 1))
EOF
"$JDK/bin/javac" -nowarn -cp "$JAR" -d "$OUT/patch/classes" "$SRC"

COMMON=(-de "$DSN" -mt 1 -ll TRACE --debug.enable_detailed_logging=true "$@")
timeout 600 "$JDK/bin/java" -cp "$OUT/patch/classes:$JAR" app.freerouting.Freerouting \
  "${COMMON[@]}" -do "$OUT/java.ses" -dl "--user_data_path=$OUT/user_data" >"$OUT/java.log" 2>&1 || true
timeout 600 "$BIN" "${COMMON[@]}" -do "$OUT/cpp.ses" >"$OUT/cpp.log" 2>&1 || true
echo "wrote $OUT/java.log and $OUT/cpp.log; compare with tools/route_trace_diff.py $OUT/java.log $OUT/cpp.log"
