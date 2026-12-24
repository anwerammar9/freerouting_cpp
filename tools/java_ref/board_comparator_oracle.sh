#!/usr/bin/env bash
# T405/T406: regenerate tests/data/expected/board_comparator/*.txt, the Java 2.1 `--compare-boards=a,b` report
# (stdout without the log lines). Compare with: build/freerouting --compare-boards=a,b | grep -v '^\[20'
# Env: FREEROUTING_JAR, JAVA25_HOME (see build.sh).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
JAR="${FREEROUTING_JAR:-$HOME/.cache/freerouting-gradle-build/libs/freerouting-2.1.0-executable.jar}"
JDK="${JAVA25_HOME:-$HOME/.local/opt/jdk-25.0.5.1+2}"
D="$ROOT/tests/data"
E="${BOARD_COMPARATOR_OUT:-$D/expected/board_comparator}"
mkdir -p "$E"
run() { # <case> <dsn 1> <dsn 2>
  "$JDK/bin/java" -jar "$JAR" --compare-boards="tests/data/$2,tests/data/$3" 2>&1 | grep -v '^20[0-9][0-9]-' > "$E/$1.txt" || true
  echo "$E/$1.txt"
}
cd "$ROOT"
run same Issue026-J2_reference.dsn Issue026-J2_reference.dsn
run routed Issue103-Board-Unrouted.dsn Issue103-Board-Routed.dsn
run diffboards Issue026-J2_reference.dsn Issue029-hw48na.dsn
run mars BBD_Mars-64.dsn Issue102-Mars-64-revE-rot00.dsn
