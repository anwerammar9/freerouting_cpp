#!/usr/bin/env python3
"""Tests for the review-site generator.

    python3 tools/test_review_site.py

Runs against the real repository, because the generator's whole job is to be
right about this tree. Nothing here asserts that the port is correct; it asserts
that the site describes the port accurately.
"""

from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from review import model, render  # noqa: E402
from review.highlight import highlight, numbered  # noqa: E402

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CSV = os.path.join(REPO, "JavaToCppClassMap.csv")


class CodeLineCount(unittest.TestCase):
    def test_drops_blanks_and_comments(self):
        source = """// header comment
/* block
   comment */
int main() {

    return 0;  // trailing comment counts as code
}
"""
        self.assertEqual(model.code_line_count(source, "cpp"), 3)

    def test_block_comment_sharing_a_line_with_code(self):
        self.assertEqual(model.code_line_count("/* c */ int x;", "cpp"), 1)
        self.assertEqual(model.code_line_count("/* a\nb */ int x;", "cpp"), 1)
        self.assertEqual(model.code_line_count("int x; /* why */", "cpp"), 1)
        self.assertEqual(model.code_line_count("int x; /* opens\nand runs on */", "cpp"), 1)
        self.assertEqual(model.code_line_count("/* just\na comment */", "cpp"), 0)


class SnakeVariants(unittest.TestCase):
    def test_plain_camel_case(self):
        self.assertIn("get_trace_connection_shape", model.snake_variants("getTraceConnectionShape"))

    def test_acronyms_get_both_spellings(self):
        variants = model.snake_variants("getDSNFile")
        self.assertTrue({"get_dsn_file", "get_d_s_n_file"} & variants, variants)


class Highlighting(unittest.TestCase):
    def test_keyword_inside_a_string_is_not_highlighted(self):
        out = highlight('const char* s = "return class";', "cpp")
        # `const` and `char` are the only keywords here; `return` and `class`
        # sit inside the string literal and must stay part of it.
        self.assertEqual(out.count('class="k"'), 2)
        self.assertIn('<span class="s">&quot;return class&quot;</span>', out)

    def test_comment_markers_inside_strings_survive(self):
        out = highlight('String s = "hi // not a comment";', "java")
        self.assertNotIn('class="c"', out)

    def test_every_line_gets_a_numbered_anchor(self):
        out = numbered("a\nb\nc", "cpp", "x")
        self.assertEqual(out.count('id="x'), 3)
        self.assertIn('id="xL3"', out)


class Resolution(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.pairs = model.load_pairs(REPO, CSV)
        cls.by_key = {f"{p.java_package}.{p.java_class}": p for p in cls.pairs}

    def test_package_wins_over_bare_class_name(self):
        # The class map pairs this with src/board/Component.h; the parser's own
        # Component.h sits in a directory matching the Java package.
        pair = self.by_key["io.specctra.parser.Component"]
        self.assertEqual(pair.header, "src/designforms/specctra/parser/Component.h")
        self.assertEqual(pair.overrode_class_map, "src/board/Component.h")

    def test_dead_files_are_never_offered(self):
        for pair in self.pairs:
            for source in pair.cpp:
                self.assertNotIn(source.path, model.DEAD_FILES, f"{pair.slug} points at dead code")

    def test_drill_item_uses_its_canonical_header(self):
        pair = next(p for p in self.pairs if p.java_class == "DrillItem")
        self.assertEqual(pair.header, "src/board/Via.h")

    def test_every_resolved_file_exists(self):
        for pair in self.pairs:
            for source in pair.cpp:
                self.assertTrue(os.path.exists(os.path.join(REPO, source.path)), source.path)

    def test_shared_headers_are_grouped_both_ways(self):
        shared = [p for p in self.pairs if p.shares_cpp_with]
        self.assertTrue(shared, "expected some Java classes to share a C++ file")
        for pair in shared:
            self.assertEqual(pair.group_java_lines,
                             sum(other.java_lines for other in self.pairs
                                 if other.header == pair.header))


class Layout(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.pairs = model.load_pairs(REPO, CSV)

    def test_out_path_mirrors_the_package(self):
        pair = next(p for p in self.pairs if p.slug == "board.trace.PolylineTrace")
        self.assertEqual(pair.out_path, "board/trace/PolylineTrace.html")

    def test_storage_key_is_independent_of_the_file_layout(self):
        # Review marks are keyed by slug, so moving pages must not orphan them.
        pair = next(p for p in self.pairs if p.slug == "board.trace.PolylineTrace")
        self.assertEqual(pair.slug, "board.trace.PolylineTrace")
        self.assertNotIn("/", pair.slug)

    def test_root_package_gets_a_usable_directory(self):
        pair = next(p for p in self.pairs if p.java_package == "")
        self.assertTrue(pair.out_path.startswith("_root/"), pair.out_path)

    def test_slugs_and_paths_are_unique(self):
        for attribute in ("slug", "out_path"):
            values = [getattr(p, attribute) for p in self.pairs]
            duplicates = {v for v in values if values.count(v) > 1}
            self.assertFalse(duplicates, f"duplicate {attribute}: {sorted(duplicates)[:5]}")


class GeneratedSite(unittest.TestCase):
    """Builds a small site and checks it the way a browser would need it."""

    @classmethod
    def setUpClass(cls):
        pairs = model.load_pairs(REPO, CSV)
        cls.pairs = [p for p in pairs if p.module in ("geometry", "drc", "(root)")]
        cls.dir = tempfile.mkdtemp(prefix="review-test-")
        meta = {"generated": "now", "commit": "abc1234", "branch": "test", "pairs": len(cls.pairs)}
        render.write_site(cls.pairs, cls.dir, meta, {"html", "md"})
        cls.pages = []
        for root, _dirs, files in os.walk(cls.dir):
            cls.pages += [os.path.join(root, f) for f in files if f.endswith(".html")]

    def test_every_relative_link_resolves(self):
        broken = []
        for path in self.pages:
            page = open(path, encoding="utf-8").read()
            for href in re.findall(r'href="([^"#][^"]*\.html)"', page):
                target = os.path.normpath(os.path.join(os.path.dirname(path), href))
                if not os.path.exists(target):
                    broken.append((os.path.relpath(path, self.dir), href))
        self.assertFalse(broken, broken[:5])

    def test_overview_links_every_module(self):
        page = open(os.path.join(self.dir, "index.html"), encoding="utf-8").read()
        for module in {p.module_dir for p in self.pairs}:
            self.assertIn(f'href="{module}/index.html"', page)

    def test_export_script_keeps_its_javascript_escape(self):
        # Regression: EXPORT_JS lives in a Python literal, so a lost escape
        # level turns `replace(/\n/g, ...)` into a real newline and the whole
        # script stops parsing.
        page = open(os.path.join(self.dir, "index.html"), encoding="utf-8").read()
        self.assertIn(r"replace(/\n/g", page)
        self.assertIn(r"lines.join('\n')", page)

    def test_generated_scripts_parse(self):
        node = shutil_which("node")
        if not node:
            self.skipTest("node not available")
        checked = 0
        for path in sorted(self.pages)[:40]:
            blocks = re.findall(r"<script>(.*?)</script>", open(path, encoding="utf-8").read(), re.S)
            for index, block in enumerate(blocks):
                script = os.path.join(self.dir, f"check-{checked}-{index}.js")
                with open(script, "w", encoding="utf-8") as handle:
                    handle.write(block)
                result = subprocess.run([node, "--check", script], capture_output=True, text=True)
                self.assertEqual(result.returncode, 0,
                                 f"{os.path.relpath(path, self.dir)}: {result.stderr}")
            checked += 1

    def test_pair_page_shows_both_sides(self):
        pair = next(p for p in self.pairs if p.java and p.cpp)
        page = open(os.path.join(self.dir, pair.out_path), encoding="utf-8").read()
        self.assertIn(pair.java.path, page)
        self.assertIn(pair.cpp[0].path, page)
        self.assertIn('id="mark-reviewed"', page)

    def test_markdown_has_a_module_table(self):
        text = open(os.path.join(self.dir, "REVIEW.md"), encoding="utf-8").read()
        self.assertIn("## Modules", text)
        self.assertIn("## Every pair, by module", text)
        self.assertNotIn("\\n", text, "markdown should hold real newlines")

    def test_refuses_to_overwrite_a_foreign_directory(self):
        foreign = tempfile.mkdtemp(prefix="review-foreign-")
        with open(os.path.join(foreign, "my-notes.txt"), "w") as handle:
            handle.write("do not delete me")
        with self.assertRaises(SystemExit):
            render.write_site(self.pairs, foreign, {"generated": "", "commit": "", "branch": "",
                                                    "pairs": 0}, {"md"})
        self.assertTrue(os.path.exists(os.path.join(foreign, "my-notes.txt")))

    @classmethod
    def tearDownClass(cls):
        import shutil
        shutil.rmtree(cls.dir, ignore_errors=True)


def shutil_which(name: str):
    import shutil
    return shutil.which(name)


if __name__ == "__main__":
    unittest.main(verbosity=2)
