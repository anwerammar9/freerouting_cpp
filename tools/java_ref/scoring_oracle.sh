#!/usr/bin/env bash
# T703: regenerate tests/data/expected/scoring/ with the Java 2.1 jar:
#   scoring_report.txt   - tools/java_ref/ScoringOracle.java on board_statistics.json (BoardScoreBreakdown summary,
#                          ScoringWeightComparison reports)
#   benchmark_scores.json - `--calculate-benchmark-scores` on benchmark_runs.json
# Env: FREEROUTING_JAR, JAVA25_HOME (see build.sh).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
JAR="${FREEROUTING_JAR:-$HOME/.cache/freerouting-gradle-build/libs/freerouting-2.1.0-executable.jar}"
JDK="${JAVA25_HOME:-$HOME/.local/opt/jdk-25.0.5.1+2}"
OUT_CLASSES="$(mktemp -d)"
trap 'rm -rf "$OUT_CLASSES"' EXIT
"$JDK/bin/javac" -cp "$JAR" -d "$OUT_CLASSES" "$ROOT/tools/java_ref/ScoringOracle.java"
E="${SCORING_OUT:-$ROOT/tests/data/expected/scoring}"
mkdir -p "$E"
"$JDK/bin/java" -cp "$JAR:$OUT_CLASSES" ScoringOracle "$E/board_statistics.json" "$E/scoring_report.txt"
echo "$E/scoring_report.txt"
"$JDK/bin/java" -jar "$JAR" --calculate-benchmark-scores --input="$E/benchmark_runs.json" \
  --output="$E/benchmark_scores.json" > /dev/null 2>&1
echo "$E/benchmark_scores.json"
