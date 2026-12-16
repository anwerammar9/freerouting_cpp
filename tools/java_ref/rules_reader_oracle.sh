#!/usr/bin/env bash
# T204a: regenerate tests/data/expected/rules_reader/*.txt with tools/java_ref/RulesReaderOracle.java
# (Java RulesReader.read applied to a loaded board). Checked by src/designforms/specctra/RulesReader_test.cpp.
# Env: FREEROUTING_JAR, JAVA25_HOME (see build.sh).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
JAR="${FREEROUTING_JAR:-$HOME/.cache/freerouting-gradle-build/libs/freerouting-2.1.0-executable.jar}"
JDK="${JAVA25_HOME:-$HOME/.local/opt/jdk-25.0.5.1+2}"
OUT_CLASSES="$(mktemp -d)"
trap 'rm -rf "$OUT_CLASSES"' EXIT
"$JDK/bin/javac" -cp "$JAR" -d "$OUT_CLASSES" "$ROOT/tools/java_ref/RulesReaderOracle.java"
D="$ROOT/tests/data"
E="$D/expected/rules_reader"
mkdir -p "$E"
run() { # <case> <dsn> <rules> <design name>
  "$JDK/bin/java" -cp "$JAR:$OUT_CLASSES" RulesReaderOracle "$D/$2" "$D/$3" "$4" "$E/$1.txt" > /dev/null 2>&1
  echo "$E/$1.txt"
}
run Issue107 Issue107-freq_teiler_200kHz_kicad.dsn Issue107-freq_teiler_200kHz_kicad.rules freq_teiler_200kHz_kicad
run Issue107_changed Issue107-freq_teiler_200kHz_kicad.dsn rules_reader/Issue107-changed.rules freq_teiler_200kHz_kicad
run Issue029 Issue029-hw48na.dsn Issue029-hw48na.rules hw48na
