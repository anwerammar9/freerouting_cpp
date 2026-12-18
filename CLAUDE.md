# CLAUDE.md — Freerouting C++ Migration

## Project

Freerouting Java → C++20 PCB autorouter migration. The Java 2.1 source, kept as `.md` files next to the C++ (`src/**/ClassName.md`), is truth. Goal: headless routing parity (load DSN → route → write SES).

## Source of Truth

Read these files at session start:
```
SOURCE_OF_TRUTH/README.md          — Quick status
SOURCE_OF_TRUTH/TASKS.md           — Task queue (what to do next; run by loop_migration.sh)
SOURCE_OF_TRUTH/01_MEMORY.md       — Architecture, conventions, gotchas
SOURCE_OF_TRUTH/02_PROGRESS.md     — Module-by-module status
SOURCE_OF_TRUTH/03_MISSING.md      — What's missing
SOURCE_OF_TRUTH/04_IMPLEMENTATION_PLAN.md — Phased plan
SOURCE_OF_TRUTH/05_WORK_PACKAGES.md      — Agent work packages
SOURCE_OF_TRUTH/CONVENTIONS.md     — C++20 patterns, naming, testing
```

## Build Commands

```bash
# Configure (one-time)
conan install . --build=missing -of build
cmake -G Ninja -B build -S . \
  -DCMAKE_TOOLCHAIN_FILE=build/build/Release/generators/conan_toolchain.cmake \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_POLICY_DEFAULT_CMP0091=NEW \
  -DCMAKE_PREFIX_PATH=build/build/Release/generators

# Build module
cmake --build build --target freerouting_board -j$(nproc)

# Run tests
ctest --test-dir build --output-on-failure
```

### Sanitizer builds (T618)

Own build dirs, RelWithDebInfo (mapped to Conan's Release packages). ASan objects need ~2x memory (`-j5` on 8 GB),
and `build-asan` takes ~20 GB on disk (every test executable is ~110 MB).

```bash
cmake -G Ninja -B build-asan -S . \
  -DCMAKE_TOOLCHAIN_FILE=build/build/Release/generators/conan_toolchain.cmake \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_POLICY_DEFAULT_CMP0091=NEW \
  -DCMAKE_PREFIX_PATH=build/build/Release/generators \
  -DFREEROUTING_SANITIZE=address,undefined          # build-tsan: -DFREEROUTING_SANITIZE=thread
cmake --build build-asan -j5
# Never the parity tests here (slow binaries change the routes). Leaks off until T618a/T618b are done.
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 \
  ctest --test-dir build-asan -LE parity -j6
# TSan: the optimizer runs its candidates on cores - 1 threads even with -mt 1
cmake --build build-tsan --target freerouting -j5
build-tsan/freerouting -de tests/data/Issue558-dev-board.dsn -do /tmp/x.ses -mt 1
```

## Key Rules

1. **The Java source in `src/**/*.md`** is the reference — port faithfully. Each `.md` sits next to the C++ file it
   was ported into and holds the Java file(s) in ```` ```java ```` blocks under a `## `java/app/freerouting/...`` header
   (one class map entry may hold several Java files). Java path → `.md`: `SOURCE_OF_TRUTH/JAVA_SOURCE_MAP.tsv`, or
   `grep -rl 'X.java' src --include='*.md'`. Java line numbers in specs count from the first line inside the block.
   The `java/` tree is gone (backup: `~/.local/share/freerouting/java-2.1.0-src.tar.gz`; the 2.1 jar for the oracles
   and `tools/parity_regen.sh` is `~/.cache/freerouting-gradle-build/libs/freerouting-2.1.0-executable.jar`)
2. **3 files per class**: `.h`, `.cpp`, `_test.cpp`
3. **C++20 only**: smart pointers, RAII, `std::optional`, `#pragma once`
4. **Naming**: PascalCase classes, snake_case functions, trailing `_` for private
5. **Layering**: `freerouting_core` is leaf (no deps). BoardStatistics goes in `freerouting_scoring` lib
6. **Never include** `src/board/Components.h/.cpp` — it's dead code
7. **Java nets are 1-based** for RatsNest indexing
8. **Both** `ctest` AND `run_tests` must pass

## Critical Gotchas

- `Item::get_normal_contacts()` base returns `{}` — Trace overrides
- `DrillItem` canonical = `Via.h` (DrillItem base, Via, Pin)
- No JSON serializer — hand-roll matching Java `@SerializedName`
- `Components.h/.cpp` is DEAD CODE — canonical is in `Component.h`

## Session Shutdown

Before ending, update:
1. `SOURCE_OF_TRUTH/TASKS.md` — task status + `- result:` line
2. Relevant `docs/migration/MIGRATION_*.md` — add notes

02–05 and `docs/migration/INDEX.md` are historical; they are refreshed in bulk by task T705.
