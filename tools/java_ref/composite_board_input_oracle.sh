#!/usr/bin/env bash
# T710: regenerate tests/data/expected/composite_board_input/*.txt with tools/java_ref/CompositeBoardInputOracle.java
# (Java CompositeBoardInput.assembleBoard, DefaultSettings as the settings prototype): the job name and format, the
# merged router settings and the board statistics, both as Gson JSON.
# Env: FREEROUTING_JAR, JAVA25_HOME (see build.sh).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
JAR="${FREEROUTING_JAR:-$HOME/.cache/freerouting-gradle-build/libs/freerouting-2.1.0-executable.jar}"
JDK="${JAVA25_HOME:-$HOME/.local/opt/jdk-25.0.5.1+2}"
OUT_CLASSES="$(mktemp -d)"
trap 'rm -rf "$OUT_CLASSES"' EXIT
"$JDK/bin/javac" -cp "$JAR" -d "$OUT_CLASSES" "$ROOT/tools/java_ref/CompositeBoardInputOracle.java"
D="$ROOT/tests/data"
E="${COMPOSITE_OUT:-$D/expected/composite_board_input}"
mkdir -p "$E"
run() { # <case> <design> [rules|-] [session]
  local name="$1"; shift
  "$JDK/bin/java" -cp "$JAR:$OUT_CLASSES" CompositeBoardInputOracle "$E/$name.txt" "$@" > /dev/null 2>&1
  echo "$E/$name.txt"
}
run dsn "$D/Issue026-J2_reference.dsn"
run ses "$D/Issue026-J2_reference.dsn" - "$D/Issue026-J2_reference.ses"
run rules "$D/Issue107-freq_teiler_200kHz_kicad.dsn" "$D/rules_reader/Issue107-changed.rules"
run mars "$D/BBD_Mars-64.dsn" - "$D/Issue593-BBD_Mars-64.ses"
