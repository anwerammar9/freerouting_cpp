"""Pairing and review signals for the Java -> C++ migration review site.

Ground truth, in order of trust:

  1. ``JavaToCppClassMap.csv``  - the generated class map (tools/generate_java_cpp_mapping.py).
  2. on-disk files              - every path from the CSV is re-checked, and a
                                  stale/absent ``cpp_header`` falls back to a
                                  simple-name lookup under ``src/``.
  3. ``DEAD_FILES``             - the handful of uncompiled duplicates called
                                  out in CLAUDE.md / 01_MEMORY.md, so the
                                  resolver never points a reviewer at dead code.

Every derived number carries the method that produced it, because several are
heuristics (method coverage is name matching, nothing more) and a review aid
that hides its own uncertainty is worse than no aid at all.
"""

from __future__ import annotations

import csv
import os
import re
from dataclasses import dataclass, field

# Uncompiled duplicates. CLAUDE.md: "Never include src/board/Components.h/.cpp
# - it's dead code"; 01_MEMORY.md gotcha 33: board/DrillItem.h is a stale
# duplicate, the canonical declaration lives in src/board/Via.h.
DEAD_FILES = {
    "src/board/Components.h": "dead code, canonical Components is in src/board/Component.h",
    "src/board/Components.cpp": "dead code, canonical Components is in src/board/Component.h",
    "src/board/DrillItem.h": "stale duplicate, canonical DrillItem is in src/board/Via.h",
    "src/board/DrillItem.cpp": "stale duplicate, canonical DrillItem is in src/board/Via.h",
}

# Java classes whose C++ home is a file with a different name. Only entries
# verified against the migration docs belong here - an unverified alias would
# fabricate a mapping, which is exactly what the class map generator avoids.
CANONICAL_OVERRIDES = {
    "DrillItem": "src/board/Via.h",
    "Components": "src/board/Component.h",
}

# Java top-level package -> the module a reviewer thinks in, and the migration
# doc that covers it. The port renamed one tree: Java ``io.specctra`` lives
# under ``src/designforms/specctra``, so ``io`` is shown as ``designforms``.
MODULES = {
    "autoroute": ("autoroute", "MIGRATION_autoroute.md"),
    "board": ("board", "MIGRATION_board.md"),
    "io": ("designforms", "MIGRATION_designforms.md"),
    "core": ("core", "MIGRATION_core.md"),
    "settings": ("settings", "MIGRATION_settings.md"),
    "geometry": ("geometry", "MIGRATION_geometry.md"),
    "datastructures": ("datastructures", "MIGRATION_datastructures.md"),
    "rules": ("rules", "MIGRATION_rules.md"),
    "management": ("management", "MIGRATION_management.md"),
    "drc": ("drc", "MIGRATION_drc.md"),
    "logger": ("logger", "MIGRATION_logger.md"),
    "constants": ("constants", "MIGRATION_constants.md"),
    "interactive": ("interactive", "MIGRATION_interactive.md"),
    # No migration doc: these are the trees the headless port leaves out, plus
    # the odds and ends that never had one.
    "gui": ("gui", ""),
    "analytics": ("analytics", ""),
    "api": ("api", ""),
    "debug": ("debug", ""),
    "util": ("util", ""),
    "": ("(root)", ""),
}

# Comment markers that a reviewer wants to see before reading a single line.
MARKER_PATTERNS = [
    ("divergence", re.compile(r"divergen", re.I), "known difference from Java"),
    ("parity", re.compile(r"java parity", re.I), "deliberately kept Java quirk"),
    ("not-ported", re.compile(r"not\s+ported|never\s+ported|no[tn]\b[^.]{0,20}ported", re.I),
     "Java behaviour left out"),
    ("todo", re.compile(r"\bTODO\b|\bFIXME\b|\bXXX\b"), "unfinished work"),
    ("interim", re.compile(r"\binterim\b|\bplaceholder\b|\bstub\b", re.I), "temporary implementation"),
]

JAVA_KEYWORDS = set("""abstract assert boolean break byte case catch char class const continue default do
double else enum extends final finally float for goto if implements import instanceof int interface long
native new package private protected public return short static strictfp super switch synchronized this
throw throws transient try void volatile while true false null var record yield sealed permits""".split())

CPP_KEYWORDS = set("""alignas alignof and and_eq asm auto bitand bitor bool break case catch char char8_t
char16_t char32_t class compl concept const consteval constexpr constinit const_cast continue co_await
co_return co_yield decltype default delete do double dynamic_cast else enum explicit export extern false
float for friend goto if inline int long mutable namespace new noexcept not not_eq nullptr operator or
or_eq private protected public register reinterpret_cast requires return short signed sizeof static
static_assert static_cast struct switch template this thread_local throw true try typedef typeid typename
union unsigned using virtual void volatile wchar_t while xor xor_eq override final""".split())

# Java control keywords that look like a method call at a glance.
_NOT_A_METHOD = {"if", "for", "while", "switch", "catch", "synchronized", "return", "new", "do", "else", "try"}

_JAVA_METHOD = re.compile(
    r"^[ \t]*(?:(?:public|protected|private|static|final|abstract|synchronized|native|default|strictfp)\s+)*"
    r"(?:<[^>]+>\s*)?"
    r"(?P<ret>[A-Za-z_$][\w$.<>,\[\] ?]*)\s+"
    r"(?P<name>[a-z_$]\w*)\s*\(",
    re.M,
)


def _read(path: str) -> str:
    with open(path, "r", encoding="utf-8", errors="replace") as handle:
        return handle.read()


def code_line_count(text: str, language: str) -> int:
    """Lines that carry code: blank lines and comment-only lines dropped.

    A heuristic, and deliberately a line-oriented one - it does not track
    string literals, so a ``"/*"`` inside a string would start a phantom block.
    That is rare in this tree, and the point is a figure comparable between the
    two languages, which raw line counts are not.
    """
    count = 0
    in_block = False
    for raw in text.splitlines():
        line = raw.strip()
        if in_block:
            end = line.find("*/")
            if end < 0:
                continue
            in_block = False
            line = line[end + 2:].strip()
        # Drop every block comment that opens and closes on this line, so
        # `/* why */ do_it();` still counts as a line of code.
        while True:
            start = line.find("/*")
            if start < 0:
                break
            end = line.find("*/", start + 2)
            if end < 0:
                in_block = True
                line = line[:start].strip()
                break
            line = (line[:start] + " " + line[end + 2:]).strip()
        comment = line.find("//")
        if comment >= 0:
            line = line[:comment].strip()
        if line:
            count += 1
    return count


def java_methods(text: str, class_name: str) -> list[str]:
    """Method names declared in a Java source file. Heuristic: a regex over
    declaration-shaped lines, minus constructors and control keywords."""
    found: list[str] = []
    seen: set[str] = set()
    for match in _JAVA_METHOD.finditer(text):
        name = match.group("name")
        ret = match.group("ret").strip()
        if name in _NOT_A_METHOD or ret in _NOT_A_METHOD:
            continue
        if name == class_name or ret.endswith("="):
            continue
        if name in seen:
            continue
        seen.add(name)
        found.append(name)
    return found


def snake_variants(name: str) -> set[str]:
    """Plausible C++ spellings of a Java method name. The project renames
    ``getTraceConnectionShape`` to ``get_trace_connection_shape``, but acronyms
    ('toDsnString' / 'getDSNFile') have more than one defensible spelling, so
    accept any of them rather than reporting a false miss."""
    variants = {name, name.lower()}
    # camelCase -> snake_case, acronym runs kept together.
    step1 = re.sub(r"([a-z0-9])([A-Z])", r"\1_\2", name)
    step2 = re.sub(r"([A-Z]+)([A-Z][a-z])", r"\1_\2", step1)
    variants.add(step2.lower())
    # ...and with each acronym letter separated, for the other convention.
    variants.add(re.sub(r"(?<=[a-z0-9])(?=[A-Z])|(?<=[A-Z])(?=[A-Z][a-z])", "_", name).lower())
    return {v for v in variants if v}


@dataclass
class SourceFile:
    path: str
    text: str
    code_lines: int
    role: str  # "java" | "header" | "impl" | "test"


@dataclass
class Marker:
    kind: str
    note: str
    path: str
    line: int
    text: str


@dataclass
class TestIndex:
    """Where the unit tests are. The project names a test after the *Java*
    class (``CompleteExpansionRoom_test.cpp``) even when the C++ class lives in
    a differently named header (``ExpansionRoom.h``), so a test is looked up by
    class name first and by ``#include`` second."""

    by_stem: dict[str, str] = field(default_factory=dict)
    by_header: dict[str, list[str]] = field(default_factory=dict)

    @classmethod
    def build(cls, repo: str) -> "TestIndex":
        index = cls()
        include = re.compile(r'#include\s+"([^"]+)"')
        for dirpath, _dirnames, filenames in os.walk(os.path.join(repo, "src")):
            for name in filenames:
                if not name.endswith("_test.cpp"):
                    continue
                rel = os.path.relpath(os.path.join(dirpath, name), repo)
                index.by_stem.setdefault(name[: -len("_test.cpp")].lower(), rel)
                text = _read(os.path.join(repo, rel))
                for header in include.findall(text):
                    index.by_header.setdefault(os.path.basename(header).lower(), []).append(rel)
        return index


@dataclass
class Pair:
    java_package: str
    java_class: str
    cpp_class: str
    status: str
    reason: str
    slug: str
    java: SourceFile | None = None
    cpp: list[SourceFile] = field(default_factory=list)
    markers: list[Marker] = field(default_factory=list)
    resolution: str = ""          # how the C++ side was found
    overrode_class_map: str = ""  # the CSV's cpp_header, when we picked a better one
    missing_methods: list[str] = field(default_factory=list)
    found_methods: int = 0
    total_methods: int = 0
    notes: list[str] = field(default_factory=list)
    # When the C++ port folded several Java classes into one file, a per-pair
    # line ratio is meaningless. These hold the other Java classes sharing the
    # same header and the Java line total of the whole group.
    shares_cpp_with: list[str] = field(default_factory=list)
    group_java_lines: int = 0
    # Tests that include this pair's header but are named after some other
    # class. They are coverage, but not this class's own test.
    neighbour_tests: list[str] = field(default_factory=list)

    @property
    def java_lines(self) -> int:
        return self.java.code_lines if self.java else 0

    @property
    def cpp_lines(self) -> int:
        return sum(f.code_lines for f in self.cpp if f.role != "test")

    @property
    def test_lines(self) -> int:
        return sum(f.code_lines for f in self.cpp if f.role == "test")

    @property
    def module(self) -> str:
        """The module this pair is filed under: the Java top-level package,
        renamed where the C++ tree differs (see MODULES)."""
        top = self.java_package.split(".")[0]
        return MODULES.get(top, (top or "(root)", ""))[0]

    @property
    def module_dir(self) -> str:
        return "_root" if self.module == "(root)" else self.module

    @property
    def module_doc(self) -> str:
        return MODULES.get(self.java_package.split(".")[0], ("", ""))[1]

    @property
    def subpackage(self) -> str:
        """The package below the module, e.g. ``trace`` for ``board.trace``."""
        return ".".join(self.java_package.split(".")[1:])

    @property
    def out_path(self) -> str:
        """Where this pair's page is written, mirroring the Java package as
        folders. The localStorage key stays ``slug``, so review marks survive a
        change of layout."""
        module = "_root" if self.module == "(root)" else self.module
        parts = [module] + self.java_package.split(".")[1:]
        return "/".join(parts + [self.java_class + ".html"])

    @property
    def header(self) -> str | None:
        for source in self.cpp:
            if source.role == "header":
                return source.path
        return None

    @property
    def ratio(self) -> float | None:
        """C++ code lines per Java code line. For a C++ file that hosts several
        Java classes the comparison is made against the whole group, otherwise
        every class but the biggest would look padded."""
        java = self.group_java_lines or self.java_lines
        if not java or not self.cpp_lines:
            return None
        return self.cpp_lines / java

    @property
    def own_test(self) -> str | None:
        for source in self.cpp:
            if source.role == "test":
                return source.path
        return None

    @property
    def has_test(self) -> bool:
        return bool(self.own_test) or bool(self.neighbour_tests)

    @property
    def method_coverage(self) -> float | None:
        if not self.total_methods:
            return None
        return self.found_methods / self.total_methods

    def marker_counts(self) -> dict[str, int]:
        counts: dict[str, int] = {}
        for marker in self.markers:
            counts[marker.kind] = counts.get(marker.kind, 0) + 1
        return counts

    def review_flags(self) -> list[str]:
        """Short, conservative reasons this pair is worth a human's attention."""
        flags: list[str] = []
        if self.status in ("ported", "header_only", "partial") and not self.cpp:
            flags.append("no C++ file found")
        if self.ratio is not None and self.ratio < 0.6:
            flags.append("C++ much shorter than Java")
        coverage = self.method_coverage
        if coverage is not None and coverage < 0.7 and self.total_methods >= 5:
            flags.append("many Java methods have no same-named C++ function")
        impl_lines = sum(f.code_lines for f in self.cpp if f.role == "impl")
        if impl_lines > 50 and not self.has_test and self.status == "ported":
            flags.append("no unit test found")
        if self.status == "partial":
            flags.append("marked partial in the class map")
        return flags


def _slug(package: str, class_name: str) -> str:
    base = f"{package}.{class_name}" if package else class_name
    return re.sub(r"[^A-Za-z0-9._-]", "_", base)


def _index_headers(src_root: str) -> dict[str, list[str]]:
    index: dict[str, list[str]] = {}
    for dirpath, _dirnames, filenames in os.walk(src_root):
        for name in filenames:
            if not name.endswith(".h"):
                continue
            path = os.path.join(dirpath, name)
            index.setdefault(name[:-2].lower(), []).append(path)
    return index


def _companions(repo: str, header_rel: str) -> list[tuple[str, str]]:
    """The .cpp and _test.cpp beside a header, as (relative path, role)."""
    stem = header_rel[:-2]
    out = []
    for suffix, role in ((".cpp", "impl"), ("_test.cpp", "test")):
        candidate = stem + suffix
        if candidate in DEAD_FILES:
            continue
        if os.path.exists(os.path.join(repo, candidate)):
            out.append((candidate, role))
    return out


def _tests_for(repo: str, java_class: str, header_rel: str, index: TestIndex,
               already: list[tuple[str, str]]) -> list[tuple[str, str]]:
    """This pair's own test file: named after the Java class, or after the
    header it was ported into."""
    have = {rel for rel, _role in already}
    out: list[tuple[str, str]] = []
    stems = [java_class.lower(), os.path.basename(header_rel)[:-2].lower()]
    for stem in stems:
        rel = index.by_stem.get(stem)
        if rel and rel not in have:
            out.append((rel, "test"))
            have.add(rel)
    return out


def collect_markers(rel_path: str, text: str) -> list[Marker]:
    markers: list[Marker] = []
    for number, line in enumerate(text.splitlines(), start=1):
        stripped = line.strip()
        if not (stripped.startswith("//") or stripped.startswith("*") or stripped.startswith("/*")):
            # Only comments count; a marker word inside code is usually an identifier.
            if "//" not in line:
                continue
        for kind, pattern, note in MARKER_PATTERNS:
            if pattern.search(line):
                markers.append(Marker(kind, note, rel_path, number, stripped[:300]))
                break
    return markers


def load_pairs(repo: str, csv_path: str) -> list[Pair]:
    header_index = _index_headers(os.path.join(repo, "src"))
    test_index = TestIndex.build(repo)
    pairs: list[Pair] = []

    with open(csv_path, newline="", encoding="utf-8") as handle:
        rows = list(csv.DictReader(handle))

    for row in rows:
        java_class = row["java_class"]
        pair = Pair(
            java_package=row["java_package"],
            java_class=java_class,
            cpp_class=row["cpp_class"],
            status=row["status"],
            reason=row["reason"],
            slug=_slug(row["java_package"], java_class),
        )

        java_rel = row["java_file"]
        if java_rel and os.path.exists(os.path.join(repo, java_rel)):
            text = _read(os.path.join(repo, java_rel))
            pair.java = SourceFile(java_rel, text, code_line_count(text, "java"), "java")
        elif java_rel:
            pair.notes.append(f"class map points at {java_rel}, which is not a file in this repo")

        header_rel = _resolve_header(repo, row, header_index, pair)
        if header_rel:
            files = [(header_rel, "header")] + _companions(repo, header_rel)
            files += _tests_for(repo, java_class, header_rel, test_index, files)
            for rel, role in files:
                text = _read(os.path.join(repo, rel))
                pair.cpp.append(SourceFile(rel, text, code_line_count(text, "cpp"), role))
                pair.markers.extend(collect_markers(rel, text))
            own = {rel for rel, _role in files}
            pair.neighbour_tests = sorted(
                set(test_index.by_header.get(os.path.basename(header_rel).lower(), [])) - own
            )

        _score_methods(pair)
        pairs.append(pair)

    _link_shared_headers(pairs)
    pairs.sort(key=lambda p: (p.java_package, p.java_class))
    return pairs


def _link_shared_headers(pairs: list[Pair]) -> None:
    """Several Java classes often live in one C++ header (the expansion rooms,
    the tile shapes). Record the grouping so the line ratio and the flags do
    not treat each of them as a stunted port of the whole file."""
    by_header: dict[str, list[Pair]] = {}
    for pair in pairs:
        header = pair.header
        if header:
            by_header.setdefault(header, []).append(pair)
    for group in by_header.values():
        if len(group) < 2:
            continue
        total = sum(p.java_lines for p in group)
        names = [p.java_class for p in group]
        for pair in group:
            pair.group_java_lines = total
            pair.shares_cpp_with = [n for n in names if n != pair.java_class]


def _package_tokens(package: str) -> set[str]:
    return {token for token in re.split(r"[.]", package.lower()) if token}


def _affinity(rel_path: str, package: str) -> int:
    """How well a C++ path matches a Java package. Simple-name equality alone
    pairs ``io.specctra.parser.Component`` with ``src/board/Component.h`` while
    ``src/designforms/specctra/parser/Component.h`` sits right there, so the
    directory has to count for something. Shared path components win; the Java
    ``io/specctra`` tree lives under ``src/designforms/specctra`` in the port,
    so an exact tree name is not required, only overlap."""
    parts = {part.lower() for part in os.path.dirname(rel_path).split(os.sep)} - {"src", ""}
    return len(parts & _package_tokens(package))


def _resolve_header(repo: str, row: dict, header_index: dict[str, list[str]], pair: Pair) -> str | None:
    java_class = row["java_class"]
    package = row["java_package"]

    override = CANONICAL_OVERRIDES.get(java_class)
    if override and os.path.exists(os.path.join(repo, override)):
        pair.resolution = "canonical file for this class (01_MEMORY.md)"
        return override

    declared = row["cpp_header"]
    declared_ok = bool(
        declared and declared not in DEAD_FILES and os.path.exists(os.path.join(repo, declared))
    )
    if declared and declared in DEAD_FILES:
        pair.notes.append(f"class map points at {declared}: {DEAD_FILES[declared]}")
    elif declared and not declared_ok:
        pair.notes.append(f"class map points at {declared}, which no longer exists")

    candidates = [
        os.path.relpath(path, repo)
        for path in header_index.get(java_class.lower(), [])
        if os.path.relpath(path, repo) not in DEAD_FILES
    ]
    if declared_ok and declared not in candidates:
        candidates.append(declared)

    if not candidates:
        pair.resolution = "no C++ file found"
        return None

    # Prefer the candidate whose directory matches the Java package; the class
    # map itself only matches simple names (see its own docstring), so it can
    # and does land on a same-named class in another module.
    best = max(_affinity(candidate, package) for candidate in candidates)
    shortlist = sorted(candidate for candidate in candidates if _affinity(candidate, package) == best)

    if declared_ok and declared in shortlist:
        pair.resolution = "from the class map"
        return declared

    chosen = shortlist[0]
    if declared_ok:
        pair.overrode_class_map = declared
        pair.notes.append(
            f"the class map pairs this with {declared}, but {chosen} sits in a directory matching the "
            f"Java package - showing that one instead (the class map matches simple names only, see T002)"
        )
        pair.resolution = "corrected: class map pointed at another module"
    elif len(shortlist) > 1:
        pair.notes.append("several C++ headers share this class name: " + ", ".join(shortlist))
        pair.resolution = "matched by class name (ambiguous)"
    else:
        pair.resolution = "matched by class name, not in the class map"
    return chosen


def _score_methods(pair: Pair) -> None:
    if not pair.java or not pair.cpp:
        return
    methods = java_methods(pair.java.text, pair.java_class)
    if not methods:
        return
    haystack = "\n".join(f.text for f in pair.cpp).lower()
    missing = []
    for method in methods:
        if not any(variant in haystack for variant in snake_variants(method)):
            missing.append(method)
    pair.total_methods = len(methods)
    pair.found_methods = len(methods) - len(missing)
    pair.missing_methods = missing
