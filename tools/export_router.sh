#!/usr/bin/env bash
# Export the C++ router (sources, build files, tests) to its own branch, without the migration material
# (java/, SOURCE_OF_TRUTH/, docs/, Gradle files, agent rules, loop scripts, analysis tools).
#
# Usage: tools/export_router.sh [source-ref] [branch]      defaults: HEAD, cpp-router
#   EXPORT_TRAILER   optional text appended to the commit message (e.g. a Co-Authored-By line)
#
# Only committed content is exported: the tree of <source-ref>, restricted to ROUTER_PATHS, plus the branch's own
# .gitignore and README.md (written below). The working tree, the index and the current branch are not touched
# (the commit is built in a temporary index). Each export is one commit on top of the previous export, so the
# branch has its own short history; nothing is exported when the router files did not change.
#
# Keep ROUTER_PATHS in step with the build: everything CMakeLists.txt / tests/CMakeLists.txt read must be listed.
set -euo pipefail

ROOT="$(git rev-parse --show-toplevel)"
cd "$ROOT"
SRC_REF="${1:-HEAD}"
BRANCH="${2:-cpp-router}"

ROUTER_PATHS=(
  CMakeLists.txt
  conanfile.txt
  .clangd
  src
  tests
  tools/dsn_token_dump          # built by CMakeLists.txt
  tools/dsn_counts_compare.py   # ctest DsnReaderJavaOracle
  tools/parity_regen.sh         # regenerates tests/data/expected/parity (needs the Java jar)
)

src_commit="$(git rev-parse --verify "$SRC_REF^{commit}")"
src_name="$(git rev-parse --abbrev-ref "$SRC_REF" 2>/dev/null || true)"
[[ -z "$src_name" || "$src_name" == "HEAD" ]] && src_name="$(git rev-parse --abbrev-ref HEAD)"
short="$(git rev-parse --short "$src_commit")"

GIT_INDEX_FILE="$(mktemp -u "${TMPDIR:-/tmp}/export_router_index.XXXXXX")"
export GIT_INDEX_FILE
trap 'rm -f "$GIT_INDEX_FILE"' EXIT

git read-tree --empty
present=()
for p in "${ROUTER_PATHS[@]}"; do
  if git cat-file -e "$src_commit:$p" 2>/dev/null; then
    present+=("$p")
  else
    echo "note: $p is not in $short, skipped" >&2
  fi
done
git ls-tree -r -z --full-tree "$src_commit" -- "${present[@]}" | git update-index -z --index-info

add_file() {  # add_file <path> < content
  local blob
  blob="$(git hash-object -w --stdin)"
  git update-index --add --cacheinfo "100644,$blob,$1"
}

add_file .gitignore <<'EOF'
# Branch cpp-router: the C++ router only (sources, build files, tests). It is exported from the migration branch by
# tools/export_router.sh there; change the router on the migration branch, not here. Everything else is ignored.
/*
!/.gitignore
!/README.md
!/CMakeLists.txt
!/conanfile.txt
!/.clangd
!/src/
!/tests/
!/tools/
/tools/*
!/tools/dsn_token_dump/
!/tools/dsn_counts_compare.py
!/tools/parity_regen.sh

# Build output and caches inside the kept directories
build*/
CMakeFiles/
__pycache__/
*.pyc
EOF

add_file README.md <<'EOF'
# Freerouting C++ router

C++20 port of the [Freerouting](https://github.com/freerouting/freerouting) 2.1 PCB autorouter, headless:
load a Specctra `.dsn` design, autoroute it, write a Specctra `.ses` session. The Java code is the reference; this
branch holds only the router and its tests, exported from the migration branch (`tools/export_router.sh` there).

## Build

Needs CMake ≥ 3.20, a C++20 compiler (built and tested with GCC 15) and Conan 2 (Boost headers, GoogleTest).

```bash
conan install . --build=missing -of build
cmake -B build -S . \
  -DCMAKE_TOOLCHAIN_FILE=build/build/Release/generators/conan_toolchain.cmake \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_POLICY_DEFAULT_CMP0091=NEW \
  -DCMAKE_PREFIX_PATH=build/build/Release/generators
cmake --build build -j$(nproc)
```

## Route a board

```bash
build/freerouting -de board.dsn -do board.ses -mt 1
build/freerouting --help        # all options
```

`-mt 1` with default settings is the configuration the parity tests check against Java 2.1.

## Test

```bash
ctest --test-dir build -j$(nproc)          # everything
ctest --test-dir build -L parity           # SES byte-identical to Java 2.1 on the parity boards
ctest --test-dir build -L parity -LE slow  # the fast part of it
```

The `parity` tests compare the routed SES with stored Java 2.1 output (`tests/data/expected/parity/`). They run
serially because the router has wall-clock time limits; leave them out (`-LE parity`) on slow or instrumented builds.
EOF

tree="$(git write-tree)"
parent=""
if git rev-parse --verify --quiet "refs/heads/$BRANCH" >/dev/null; then
  parent="$(git rev-parse "refs/heads/$BRANCH")"
  if [[ "$(git rev-parse "$parent^{tree}")" == "$tree" ]]; then
    echo "$BRANCH is already up to date with $src_name@$short"
    exit 0
  fi
fi

message="export: C++ router from $src_name@$short

Source commit: $src_commit
Paths: ${present[*]}, plus this branch's .gitignore and README.md."
if [[ -n "${EXPORT_TRAILER:-}" ]]; then
  message+=$'\n\n'"$EXPORT_TRAILER"
fi

commit="$(git commit-tree "$tree" ${parent:+-p "$parent"} -m "$message")"
git update-ref "refs/heads/$BRANCH" "$commit" ${parent:+"$parent"}
echo "$BRANCH -> $(git rev-parse --short "$commit") ($(git ls-tree -r "$commit" | wc -l) files, from $src_name@$short)"
