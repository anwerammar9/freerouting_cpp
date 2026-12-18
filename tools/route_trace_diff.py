#!/usr/bin/env python3
"""Find the first divergence between a Java and a C++ TRACE route log.

Usage: tools/route_trace_diff.py java.log cpp.log [--context N] [--dump-dir DIR]

Both logs come from tools/java_ref/maze_trace.sh (or any run with -ll TRACE and
--debug.enable_detailed_logging=true; MAZE_POP records need the patched Java). The records the two
ports write with the same text are normalised (timestamps, the C++ IntBox spelling, room ids, float
precision) and compared line by line: fanout pin outcomes, room completion (COMPLETE_ROOM*,
ROOM_EDGE_REMOVE*, ROOM_COMPLETE_SYNC), door section assignment (RAW_SECTION assign, rounded) and
expansion list pops (MAZE_POP). Exits 0 when the normalised logs are equal, 1 otherwise.
"""

import argparse
import os
import re
import sys

KEEP = re.compile(
    r"(ROOM_EDGE_REMOVE (start|enlarged|applied|complete_shape)|COMPLETE_ROOM [a-z_]+"
    r"|\[pin_[a-z_]+\]|RAW_SECTION assign|MAZE_POP|ROOM_COMPLETE_SYNC)"
)
CPP_BOX = re.compile(r"IntBox(IntBox)?\[\((-?\d+),(-?\d+)\), \((-?\d+),(-?\d+)\)\]")


def normalise(path):
    out = []
    with open(path, encoding="utf-8", errors="replace") as handle:
        for line in handle:
            match = KEEP.search(line)
            if not match:
                continue
            text = line[match.start():].rstrip()
            if text.startswith("RAW_SECTION"):
                door = re.search(r"door=([A-Za-z]+)/bounds=(\[[^\]]*\])/dim=(\d)", text)
                section = re.search(r"selected_section=(\d+)", text).group(1)
                expansion = float(re.search(r"expansionValue=([-0-9.E]+)", text).group(1))
                sorting = float(re.search(r"sortingValue=([-0-9.E]+)", text).group(1))
                text = "RAW sel=%s ev=%.0f sv=%.0f %s" % (
                    section, expansion, sorting, door.group(0) if door else "door=?")
            text = CPP_BOX.sub(r"[(\2,\3)..(\4,\5)]", text)
            text = re.sub(r", room_id=\d+", "", text)
            text = re.sub(r", durationMs=\d+", "", text)
            if "[pin_" in text:
                text = re.sub(r":\s*\S+$", "", text)
                # Java names the items of the connection (Item.toString()), the C++ does not.
                text = re.sub(r"Failed to route connection between .*?(, because|\.$)", r"Failed to route connection\1", text)
            out.append(text)
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("java_log")
    parser.add_argument("cpp_log")
    parser.add_argument("--context", type=int, default=4)
    parser.add_argument("--dump-dir", help="also write the normalised logs here")
    args = parser.parse_args()

    java = normalise(args.java_log)
    cpp = normalise(args.cpp_log)
    if args.dump_dir:
        os.makedirs(args.dump_dir, exist_ok=True)
        for name, lines in (("java.n", java), ("cpp.n", cpp)):
            with open(os.path.join(args.dump_dir, name), "w") as handle:
                handle.write("\n".join(lines) + "\n")

    for index, (java_line, cpp_line) in enumerate(zip(java, cpp)):
        if java_line != cpp_line:
            break
    else:
        if len(java) == len(cpp):
            print("no divergence (%d records)" % len(java))
            return 0
        index = min(len(java), len(cpp))

    print("first divergence at record %d (java %d records, cpp %d records)" % (index + 1, len(java), len(cpp)))
    start = max(0, index - args.context)
    for label, lines in (("java", java), ("cpp", cpp)):
        print("--- %s" % label)
        for number in range(start, min(len(lines), index + args.context + 1)):
            marker = ">>" if number == index else "  "
            print("%s %6d %s" % (marker, number + 1, lines[number][:300]))
    return 1


if __name__ == "__main__":
    sys.exit(main())
