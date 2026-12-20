#!/usr/bin/env bash
# T204c: regenerate tests/data/expected/dsn_writer/*.dsn with tools/java_ref/DsnWriterOracle.java
# (Java DsnWriter.write of a loaded board). Golden files for the C++ writer (see docs/migration/MIGRATION_designforms.md).
# Env: FREEROUTING_JAR, JAVA25_HOME (see build.sh).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
JAR="${FREEROUTING_JAR:-$HOME/.cache/freerouting-gradle-build/libs/freerouting-2.1.0-executable.jar}"
JDK="${JAVA25_HOME:-$HOME/.local/opt/jdk-25.0.5.1+2}"
OUT_CLASSES="$(mktemp -d)"
trap 'rm -rf "$OUT_CLASSES"' EXIT
"$JDK/bin/javac" -cp "$JAR" -d "$OUT_CLASSES" "$ROOT/tools/java_ref/DsnWriterOracle.java"
D="$ROOT/tests/data"
E="${DSN_WRITER_OUT:-$D/expected/dsn_writer}"
mkdir -p "$E"
run() { # <case> <dsn> <design name> [compat]
  "$JDK/bin/java" -cp "$JAR:$OUT_CLASSES" DsnWriterOracle "$D/$2" "$3" "$E/$1.dsn" ${4:-} > /dev/null 2>&1
  echo "$E/$1.dsn"
}
run Issue026 Issue026-J2_reference.dsn J2_reference
run BBD_Mars-64 BBD_Mars-64.dsn BBD_Mars-64
run Issue107 Issue107-freq_teiler_200kHz_kicad.dsn freq_teiler_200kHz_kicad
run Issue029 Issue029-hw48na.dsn hw48na
run Issue103 Issue103-Board-Unrouted.dsn Board-Unrouted
run Issue070 Issue070-Autorouter_FQ101_PCB_2022-05-13.dsn Autorouter_FQ101_PCB_2022-05-13
run Issue026_compat Issue026-J2_reference.dsn J2_reference compat
