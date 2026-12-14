#!/usr/bin/env bash
# T619: regenerate the expected SES files of the parity tests with the Java 2.1 jar.
#
# Usage: tools/parity_regen.sh [--cpp] [board ...]
#   board  name of a tests/data/<board>.dsn without the extension. Without arguments every board that already
#          has a tests/data/expected/parity/<board>.java21.ses is regenerated. A new parity board is added by
#          naming it here once and registering it in tests/CMakeLists.txt (add_parity_test).
#   --cpp  write the C++ baseline <board>.cpp.ses of a regression test instead (add_regression_test, boards that
#          do not match Java yet), routed with the C++ binary; without boards: every existing *.cpp.ses.
#
# Environment:
#   FREEROUTING_JAR  executable jar (default: gradle-cache freerouting-2.1.0)
#   JAVA_BIN         java launcher (default: JAVA25_HOME / jdk-25, else JAVA_HOME, else PATH)
#   FREEROUTING_BIN  C++ binary for --cpp (default: build/freerouting)
#
# Each board is routed twice with `-mt 1` and a fresh --user_data_path; the expected file is replaced only when
# both runs are byte-identical (Java is deterministic on the parity boards, T613/T614), so a board that turns
# out to be nondeterministic can never become an oracle by accident. The command line is the one the C++ test
# uses (tests/parity/compare_ses.cmake) plus Java's `-dl`.
#
# Regenerate only for a deliberate change of routing behaviour, and say so in the commit: the files are the
# definition of "same as Java". After a Java-version change check that the C++ still matches.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
DATA_DIR="$ROOT/tests/data"
EXPECTED_DIR="$DATA_DIR/expected/parity"

mode=java
suffix=java21.ses
if [[ "${1:-}" == "--cpp" ]]; then
  mode=cpp
  suffix=cpp.ses
  shift
fi
CPP_BIN="${FREEROUTING_BIN:-$ROOT/build/freerouting}"
if [[ $mode == cpp && ! -x "$CPP_BIN" ]]; then
  echo "C++ binary not found: $CPP_BIN (set FREEROUTING_BIN)" >&2
  exit 3
fi

JAR="${FREEROUTING_JAR:-/home/anwer/.cache/freerouting-gradle-build/libs/freerouting-2.1.0-executable.jar}"
if [[ $mode == java && ! -f "$JAR" ]]; then
  echo "Executable jar not found: $JAR (set FREEROUTING_JAR)" >&2
  exit 3
fi
JAVA="${JAVA_BIN:-}"
if [[ -z "$JAVA" ]]; then
  for cand in "${JAVA25_HOME:-/home/anwer/.local/jdk-25.0.4.1+1}/bin/java" "${JAVA_HOME:-/nonexistent}/bin/java"; do
    [[ -x "$cand" ]] && { JAVA="$cand"; break; }
  done
  JAVA="${JAVA:-java}"
fi

boards=("$@")
if [[ ${#boards[@]} -eq 0 ]]; then
  shopt -s nullglob
  for f in "$EXPECTED_DIR"/*."$suffix"; do
    name="$(basename "$f" ".$suffix")"
    boards+=("$name")
  done
  shopt -u nullglob
fi
if [[ ${#boards[@]} -eq 0 ]]; then
  echo "usage: $0 board [board ...]   (no expected files in $EXPECTED_DIR yet)" >&2
  exit 2
fi

mkdir -p "$EXPECTED_DIR"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

status=0
for board in "${boards[@]}"; do
  dsn="$DATA_DIR/$board.dsn"
  if [[ ! -f "$dsn" ]]; then
    echo "$board: $dsn not found" >&2
    status=1
    continue
  fi
  # Like the C++ test, give Java a directory that holds nothing but the DSN.
  mkdir -p "$WORK/$board/input"
  cp "$dsn" "$WORK/$board/input/"
  ok=1
  for run in 1 2; do
    mkdir -p "$WORK/$board/user_data_$run"
    echo "$board: $mode run $run ..."
    if [[ $mode == java ]]; then
      cmd=("$JAVA" -jar "$JAR" -de "input/$board.dsn" -do "$board.run$run.ses" -mt 1 -dl)
    else
      cmd=("$CPP_BIN" -de "input/$board.dsn" -do "$board.run$run.ses" -mt 1)
    fi
    if ! (cd "$WORK/$board" && "${cmd[@]}" "--user_data_path=$WORK/$board/user_data_$run" >"$board.run$run.log" 2>&1) \
       || [[ ! -s "$WORK/$board/$board.run$run.ses" ]]; then
      echo "$board: $mode run $run failed, see the end of its log:" >&2
      tail -n 15 "$WORK/$board/$board.run$run.log" >&2 || true
      ok=0
      break
    fi
  done
  if [[ $ok -eq 1 ]] && ! cmp -s "$WORK/$board/$board.run1.ses" "$WORK/$board/$board.run2.ses"; then
    echo "$board: the two $mode runs differ; not an oracle, kept the old file" >&2
    diff "$WORK/$board/$board.run1.ses" "$WORK/$board/$board.run2.ses" | head -n 10 >&2 || true
    ok=0
  fi
  if [[ $ok -eq 0 ]]; then
    status=1
    continue
  fi
  cp "$WORK/$board/$board.run1.ses" "$EXPECTED_DIR/$board.$suffix"
  echo "$board: wrote tests/data/expected/parity/$board.$suffix ($(wc -c <"$EXPECTED_DIR/$board.$suffix") bytes)"
done
exit $status
