#!/usr/bin/env bash
# T204b: regenerate tests/data/expected/rules_writer/*.rules with tools/java_ref/RulesWriterOracle.java
# (Java RulesWriter.write of a loaded board). Golden files for the C++ writer (see docs/migration/MIGRATION_designforms.md).
# Env: FREEROUTING_JAR, JAVA25_HOME (see build.sh).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
JAR="${FREEROUTING_JAR:-$HOME/.cache/freerouting-gradle-build/libs/freerouting-2.1.0-executable.jar}"
JDK="${JAVA25_HOME:-$HOME/.local/opt/jdk-25.0.5.1+2}"
OUT_CLASSES="$(mktemp -d)"
trap 'rm -rf "$OUT_CLASSES"' EXIT
"$JDK/bin/javac" -cp "$JAR" -d "$OUT_CLASSES" "$ROOT/tools/java_ref/RulesWriterOracle.java"
D="$ROOT/tests/data"
E="${RULES_WRITER_OUT:-$D/expected/rules_writer}"
mkdir -p "$E"
run() { # <case> <dsn> <design name> [settings]
  "$JDK/bin/java" -cp "$JAR:$OUT_CLASSES" RulesWriterOracle "$D/$2" "$3" "$E/$1.rules" ${4:-} > /dev/null 2>&1
  echo "$E/$1.rules"
}
run Issue026 Issue026-J2_reference.dsn J2_reference
run BBD_Mars-64 BBD_Mars-64.dsn BBD_Mars-64
run Issue107 Issue107-freq_teiler_200kHz_kicad.dsn freq_teiler_200kHz_kicad
run Issue029_settings Issue029-hw48na.dsn hw48na settings
