#!/usr/bin/env python3
"""Compare Java and C++ route logs for the first divergence.

Usage: tools/first_divergence.py java.log cpp.log [--ops route_item,ripped_item,...] [--context 5]

Parses lines matching:
    [<method>] [<operation>] <message>: <impactedItems>
and also "Pass #N:" summaries. Normalises (timestamps/thread names stripped conceptually by regex).
Exits 0 when identical.
"""

import argparse
import re
import sys


COMPARE_RE = re.compile(r'\[([^\]]+)\]\s+\[(compare_trace_[a-z_]+)\]\s+(.*?):\s+(.*)$')
PASS_RE = re.compile(r'Pass\s+#(\d+):')


def clean_line(line):
    return line.rstrip()


def parse_records(log_path):
    records = []  # list of dicts
    with open(log_path, encoding="utf-8", errors="replace") as f:
        for line in f:
            line = clean_line(line)
            m = COMPARE_RE.search(line)
            if m:
                method = m.group(1)
                op = m.group(2)
                msg = m.group(3)
                impacted = m.group(4)
                records.append({
                    'type': 'trace',
                    'op': op,
                    'method': method,
                    'msg': msg,
                    'impacted': impacted,
                    'raw': line
                })
                continue
            m = PASS_RE.search(line)
            if m:
                records.append({
                    'type': 'pass',
                    'num': int(m.group(1)),
                    # Normalise away the timestamp/level/thread prefix (C++
                    # "[<ts>] DEBUG: Pass #1: ..." vs Java
                    # "<ts> DEBUG [thread] Pass #1: ...") so only the message text
                    # is compared.
                    'norm': line[m.start():],
                    'raw': line
                })
                continue
    return records


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("java_log")
    parser.add_argument("cpp_log")
    parser.add_argument("--ops", type=str, help="comma-separated ops to restrict to")
    parser.add_argument("--context", type=int, default=5)
    args = parser.parse_args()

    ops_filter = set()
    if args.ops:
        ops_filter = set(s.strip() for s in args.ops.split(','))

    java_recs = parse_records(args.java_log)
    cpp_recs = parse_records(args.cpp_log)

    if ops_filter:
        java_recs = [r for r in java_recs if r['type'] != 'trace' or r['op'] in ops_filter]
        cpp_recs = [r for r in cpp_recs if r['type'] != 'trace' or r['op'] in ops_filter]

    # Find first difference
    min_len = min(len(java_recs), len(cpp_recs))
    for i in range(min_len):
        j = java_recs[i]
        c = cpp_recs[i]
        # Compare key fields
        if j['type'] != c['type']:
            print(f"first divergence at index {i}: different record types")
            print(f"JAVA: {j['raw']}")
            print(f"CPP:  {c['raw']}")
            return 1
        if j['type'] == 'trace':
            if (j['op'] != c['op'] or j['method'] != c['method'] or
                    j['msg'] != c['msg'] or j['impacted'] != c['impacted']):
                print(f"first divergence at index {i} (trace record):")
                # context
                start = max(0, i - args.context)
                print("=== JAVA context ===")
                for k in range(start, i):
                    print(java_recs[k]['raw'])
                print(">>> DIFF JAVA:", j['raw'])
                print("=== CPP context ===")
                for k in range(start, i):
                    print(cpp_recs[k]['raw'])
                print(">>> DIFF CPP:", c['raw'])
                return 1
        elif j['type'] == 'pass':
            if j['num'] != c['num'] or j['norm'] != c['norm']:
                print(f"first divergence at index {i} (pass summary):")
                start = max(0, i - args.context)
                print("=== JAVA context ===")
                for k in range(start, i):
                    print(java_recs[k]['raw'])
                print(">>> DIFF JAVA:", j['raw'])
                print("=== CPP context ===")
                for k in range(start, i):
                    print(cpp_recs[k]['raw'])
                print(">>> DIFF CPP:", c['raw'])
                return 1

    if len(java_recs) != len(cpp_recs):
        print(f"logs end at different lengths: java={len(java_recs)} cpp={len(cpp_recs)}")
        start = max(0, min_len - args.context)
        print("=== JAVA tail ===")
        for k in range(start, len(java_recs)):
            print(java_recs[k]['raw'])
        print("=== CPP tail ===")
        for k in range(start, len(cpp_recs)):
            print(cpp_recs[k]['raw'])
        return 1

    print("equal")
    return 0


if __name__ == "__main__":
    sys.exit(main())
