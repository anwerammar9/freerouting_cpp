#!/usr/bin/env python3
"""Build a side-by-side Java / C++ review site for the Freerouting port.

    python3 tools/review_site.py                 # writes review/index.html + review/pairs/*.html
    python3 tools/review_site.py --format both   # also writes review/REVIEW.md
    python3 tools/review_site.py --only board    # only classes whose package/class/path matches
    python3 tools/review_site.py --open          # open the index in a browser when done

The pages are plain static files: no server, no network, no JavaScript
dependencies. Open review/index.html by double-clicking it.

The pairing comes from JavaToCppClassMap.csv, re-checked against what is
actually on disk; see tools/review/model.py for how each number is derived and
which of them are heuristics. Review marks you make in the pages live in that
browser's localStorage, keyed by class, so regenerating the site keeps them.
"""

from __future__ import annotations

import argparse
import os
import sys
import webbrowser

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from review.model import load_pairs  # noqa: E402
from review.render import build_meta, write_site  # noqa: E402

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("-o", "--out", default=os.path.join(REPO, "review"),
                        help="output directory (default: review/)")
    parser.add_argument("--format", choices=["html", "md", "both"], default="html",
                        help="what to write (default: html)")
    parser.add_argument("--only", default="",
                        help="keep only pairs whose package, class or file path contains this text")
    parser.add_argument("--csv", default=os.path.join(REPO, "JavaToCppClassMap.csv"),
                        help="class map to pair from")
    parser.add_argument("--open", action="store_true", help="open the index when done")
    args = parser.parse_args()

    if not os.path.exists(args.csv):
        print(f"no class map at {args.csv}\n"
              f"regenerate it with: python3 tools/generate_java_cpp_mapping.py", file=sys.stderr)
        return 1

    pairs = load_pairs(REPO, args.csv)
    if args.only:
        needle = args.only.lower()
        pairs = [
            pair for pair in pairs
            if needle in pair.java_package.lower()
            or needle in pair.java_class.lower()
            or any(needle in source.path.lower() for source in pair.cpp)
            or (pair.java and needle in pair.java.path.lower())
        ]
        if not pairs:
            print(f"nothing matches --only {args.only!r}", file=sys.stderr)
            return 1

    formats = {"html", "md"} if args.format == "both" else {args.format}
    meta = build_meta(REPO, pairs)
    written = write_site(pairs, args.out, meta, formats)

    index = os.path.join(args.out, "index.html")
    print(f"{written['pages']} files, {written['bytes'] / 1e6:.1f} MB in {args.out}")
    flagged = sum(1 for pair in pairs if pair.review_flags())
    markers = sum(len(pair.markers) for pair in pairs)
    print(f"{len(pairs)} pairs, {sum(1 for p in pairs if p.cpp)} with C++, "
          f"{flagged} worth a look, {markers} port notes in the C++")
    if "html" in formats:
        print(f"open {index}")
        if args.open:
            webbrowser.open("file://" + os.path.abspath(index))
    if "md" in formats:
        print(f"wrote {os.path.join(args.out, 'REVIEW.md')}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
