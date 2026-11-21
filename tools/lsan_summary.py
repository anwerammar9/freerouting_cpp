#!/usr/bin/env python3
"""Summarize LeakSanitizer reports by allocation site (T618).

Usage: tools/lsan_summary.py <report> [<report> ...] [--top N]

A report is what an ASan binary writes with ASAN_OPTIONS=detect_leaks=1:log_path=<prefix> (file <prefix>.<pid>).
Direct leaks are the dropped owners, indirect leaks hang off them. Both are grouped by the first three frames in
src/ (allocation machinery and std:: frames skipped) and listed by bytes.

LSan keeps at most 5000 leak groups (distinct stack, direct/indirect) and drops every chunk after that ("Too many
leaks!"): the report and its SUMMARY total are then incomplete and may miss every direct leak. The script warns; rerun
with ASAN_OPTIONS=...:malloc_context_size=12 (fewer distinct stacks) to get a complete report.
"""
import collections
import re
import sys

SKIP = re.compile(r"^(operator new|operator delete|malloc|calloc|realloc|std::|__gnu_cxx::|void std::|__libc|_start|"
                  r".*__shared_count|.*_Sp_counted|.*allocate)")
HEADER = re.compile(r"^(Direct|Indirect) leak of (\d+) byte\(s\) in (\d+) object\(s\)")
FRAME = re.compile(r"^\s+#\d+ 0x[0-9a-f]+ in (.*?) (?:\S*/freerouting_cpp/)?(src/\S+?):\d+")


def site(frames):
    project = [(function, path) for function, path in frames if not SKIP.match(function)]
    names = [f"{re.sub(r'[(<].*', '', function).replace('freerouting::', '')} [{path.split('/')[-1]}]"
             for function, path in project[:3]]
    return " <- ".join(names) or "(no frame in src/)"


def summarize(path, top):
    totals = {"Direct": collections.Counter(), "Indirect": collections.Counter()}
    objects = {"Direct": collections.Counter(), "Indirect": collections.Counter()}
    kind, size, count, frames = None, 0, 0, []
    truncated, lsan_total = False, None

    def flush():
        if kind is not None:
            key = site(frames)
            totals[kind][key] += size
            objects[kind][key] += count

    for line in open(path, errors="replace"):
        header = HEADER.match(line)
        if header:
            flush()
            kind, size, count, frames = header.group(1), int(header.group(2)), int(header.group(3)), []
            continue
        frame = FRAME.match(line)
        if frame and kind is not None:
            frames.append((frame.group(1), frame.group(2)))
        elif line.startswith("SUMMARY"):
            flush()
            kind = None
            lsan_total = line.split(":", 2)[-1].strip()
        elif line.startswith("Too many leaks!"):
            truncated = True
    flush()

    print(f"=== {path}")
    if lsan_total is not None:
        print(f"  LSan total: {lsan_total}")
    if truncated:
        print("  WARNING: LSan truncated the report to 5000 leak groups; all totals (LSan's too) are incomplete, "
              "rerun with malloc_context_size=12")
    for leak_kind in ("Direct", "Indirect"):
        counter = totals[leak_kind]
        print(f"  {leak_kind}: {sum(counter.values()) / 1e6:.1f} MB in {sum(objects[leak_kind].values())} objects, "
              f"{len(counter)} sites")
        for key, nbytes in counter.most_common(top):
            print(f"    {nbytes / 1e6:8.2f} MB {objects[leak_kind][key]:8d} obj  {key[:220]}")


if __name__ == "__main__":
    args = sys.argv[1:]
    top = 12
    if "--top" in args:
        index = args.index("--top")
        top = int(args[index + 1])
        del args[index:index + 2]
    if not args:
        print(__doc__)
        sys.exit(2)
    for report in args:
        summarize(report, top)
