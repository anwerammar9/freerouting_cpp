#!/usr/bin/env python3
"""T610: E2E sweep, C++ vs Java 2.1, over every tests/data/**/*.dsn (a measurement, not a gate).

Per board: a Java 2.1 route and a C++ route with the same flags (`-mt 1 -mp 100`, job timeout), then the Java 2.1
`-drc` scorer on both SES (the neutral quality measure: unconnected items, clearance violations). One JSON record per
board goes to <out>/records/<board>.json; a board with a record is skipped on the next run (resumable).

    tools/e2e_sweep.py run    [--out DIR] [--jobs 2] [--java-timeout 60] [--cpp-cap S] [board.dsn ...]
    tools/e2e_sweep.py render [--out DIR] [--status docs/migration/E2E_STATUS.md]
    tools/e2e_sweep.py rerun-cpp [--out DIR] [--jobs 2] [board.dsn ...]

`rerun-cpp` routes the recorded boards again with the current C++ binary and keeps each record's Java side (the
previous C++ counts and verdict move to "cpp_previous" / "verdict_previous").

`render` writes the table between the `<!-- e2e-sweep:begin -->` / `<!-- e2e-sweep:end -->` markers of E2E_STATUS.md
(appended when missing), apart from the tools/e2e_all.sh table.

Rules (plans/M5_e2e.md T610, plans/M10_production.md T610):
- Java runs with `--router.job_timeout=<java-timeout>`: Java stops the job there and still writes an SES. A board
  whose Java run reaches the cap (wall >= cap - 5 s) is "not compared".
- The C++ enforces the same job timeout (management::RoutingJobSchedulerActionThread). A C++ run that reaches it
  while Java finished is "cpp-timeout"; the outer kill (--cpp-cap, default job timeout + 120 s: past Java's 30 s grace
  period) catches a C++ that does not stop ("cpp-hang").
- Gate Q: C++ unconnected <= Java unconnected, 0 C++ clearance violations, wires and vias within +-10 % of Java.
- Java's DRC orders the items of an unconnected pair differently from run to run (T602): only counts are compared.
- Java's DRC always computes the detailed fill of every copper pour (DesignRulesChecker.getZoneIslandViolations); on
  boards with large pours that takes many minutes. It is capped (--drc-cap, 120 s); when either side's DRC does not
  finish, gate Q uses both routers' own final counts from their logs instead (marked "self-reported"): Java's last
  "(N unrouted and M violations)" / "incomplete connections: N, clearance violations: M", the C++
  "Incomplete connections: N" and its last "violations: M" (none when the optimizer did not run).
"""

import argparse
import concurrent.futures
import datetime
import functools
import json
import os
import pathlib
import re
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
DEFAULT_JAR = pathlib.Path.home() / ".cache/freerouting-gradle-build/libs/freerouting-2.1.0-executable.jar"
DEFAULT_JAVA = pathlib.Path.home() / ".local/opt/jdk-25.0.5.1+2/bin/java"
BEGIN = "<!-- e2e-sweep:begin -->"
END = "<!-- e2e-sweep:end -->"


def hhmmss(p_seconds):
    return "%02d:%02d:%02d" % (p_seconds // 3600, p_seconds // 60 % 60, p_seconds % 60)


def count_wires_vias(p_ses):
    """Counts `(wire` / `(via` inside `(network_out`, as tools/e2e_compare.sh does."""
    try:
        text = p_ses.read_text(errors="replace")
    except OSError:
        return None, None
    pos = text.find("(network_out")
    if pos < 0:
        return 0, 0
    body = text[pos:]
    return len(re.findall(r"\(wire\b", body)), len(re.findall(r"\(via\b", body))


def run_capped(p_cmd, p_log, p_cap):
    """Runs p_cmd under `timeout -s KILL p_cap` (also stops a hung JVM). Returns (exit, wall s, killed, max RSS KB);
    exit is the child's code, or "SIG<n>" when the router died from a signal (a crash)."""
    start = time.monotonic()
    with open(p_log, "wb") as log:
        proc = subprocess.Popen(["timeout", "-s", "KILL", str(p_cap)] + p_cmd, stdout=log, stderr=subprocess.STDOUT,
                                cwd=ROOT)
        _, status, usage = os.wait4(proc.pid, 0)
    wall = round(time.monotonic() - start, 1)
    code = os.waitstatus_to_exitcode(status)
    killed = code == 137 and wall >= p_cap - 1          # timeout's own kill
    if code > 128 and not killed:                       # timeout passes the child's signal on as 128 + n
        code = "SIG%d" % (code - 128)
    return code, wall, killed, usage.ru_maxrss


def drc(p_args, p_dsn, p_ses, p_out_json, p_log, p_user_dir):
    if not p_ses.exists() or p_ses.stat().st_size == 0:
        return None
    cmd = [str(p_args.java), "-Xmx2g", "-jar", str(p_args.jar), "-de", str(p_dsn), str(p_ses), "-drc", str(p_out_json),
           "--user_data_path=%s" % p_user_dir]
    code, _, killed, _ = run_capped(cmd, p_log, p_args.drc_cap)
    if killed:
        return {"error": "drc timeout"}
    try:
        report = json.loads(p_out_json.read_text())
    except (OSError, ValueError):
        return {"error": "drc exit %s" % code}
    unconnected = report.get("unconnectedItems")
    violations = report.get("violations")
    return {
        "unconnected": unconnected if isinstance(unconnected, int) else len(unconnected or []),
        "violations": violations if isinstance(violations, int) else len(violations or []),
        "quality": report.get("qualityScore"),
    }


JAVA_COUNTS = re.compile(r"\((\d+) unrouted and (\d+) violations\)|incomplete connections: (\d+), clearance "
                         r"violations: (\d+)")


def log_counts(p_log, p_is_java):
    """The router's own final (unrouted, violations) from its log; violations None when it is not logged."""
    try:
        text = p_log.read_text(errors="replace")
    except OSError:
        return None, None
    if p_is_java:
        matches = list(JAVA_COUNTS.finditer(text))
        if not matches:
            return None, None
        m = matches[-1]
        return (int(m.group(1)), int(m.group(2))) if m.group(1) is not None else (int(m.group(3)), int(m.group(4)))
    unrouted = re.findall(r"Incomplete connections: (\d+)", text)
    violations = re.findall(r"violations: (\d+)", text)
    return (int(unrouted[-1]) if unrouted else None), (int(violations[-1]) if violations else None)


def gate_q(p_rec):
    """Returns (verdict, reasons). Verdicts: pass, fail, not-compared, cpp-crash, cpp-hang, cpp-timeout,
    java-error."""
    java, cpp = p_rec["java"], p_rec["cpp"]
    if java["exit"] != 0 or not java.get("ses"):
        return "java-error", ["Java exit %s" % java["exit"]] if java["exit"] != 0 else ["no Java SES"]
    if java["hit_cap"]:
        return "not-compared", ["Java reached the %d s job timeout" % p_rec["java_timeout"]]
    if cpp["killed"]:
        return "cpp-hang", ["C++ killed after %d s" % p_rec["cpp_cap"]]
    if cpp["exit"] != 0:
        return "cpp-crash", ["C++ exit %s" % cpp["exit"]]
    if not cpp.get("ses"):
        return "cpp-crash", ["no C++ SES"]
    if cpp["wall_s"] >= p_rec["java_timeout"] - 5:
        return "cpp-timeout", ["C++ reached the %d s job timeout (Java %.0f s)" % (p_rec["java_timeout"],
                                                                                 java["wall_s"])]
    reasons = []
    jd, cd = java.get("drc") or {}, cpp.get("drc") or {}
    if "error" in jd or "error" in cd or not jd or not cd:
        p_rec["score_source"] = "self-reported"
        j_unc, _ = java["log_counts"]
        c_unc, c_viol = cpp["log_counts"]
        reasons.append("self-reported (DRC: %s)" % (jd.get("error") or cd.get("error") or "missing"))
    else:
        p_rec["score_source"] = "drc"
        j_unc, c_unc, c_viol = jd["unconnected"], cd["unconnected"], cd["violations"]
    if j_unc is not None and c_unc is not None and c_unc > j_unc:
        reasons.append("unconnected %d > %d" % (c_unc, j_unc))
    if c_viol:
        reasons.append("%d violations" % c_viol)
    for key in ("wires", "vias"):
        j, c = java[key] or 0, cpp[key] or 0
        if abs(c - j) > max(0.1 * j, 0) and not (j == 0 and c == 0):
            reasons.append("%s %d vs %d" % (key, c, j))
    failed = [r for r in reasons if not r.startswith("self-reported")]
    return ("pass" if not failed else "fail"), reasons


@functools.lru_cache(maxsize=None)
def ambiguous_stems():
    stems = [p.stem for p in (ROOT / "tests/data").rglob("*.dsn")]
    return frozenset(x for x in stems if stems.count(x) > 1)


def board_id(p_dsn):
    """The record and work directory name: the file stem, or the path below tests/data when the stem is not unique."""
    if p_dsn.stem not in ambiguous_stems():
        return p_dsn.stem
    return "__".join(p_dsn.relative_to(ROOT / "tests/data").with_suffix("").parts)


def route_flags(p_args):
    """The flags both routers get; --no-optimizer and --max-passes give a fixed amount of work (T610c)."""
    flags = ["-mt", "1", "-mp", str(p_args.max_passes), "--router.job_timeout=%s" % hhmmss(p_args.java_timeout),
             "--router.optimizer.timeout=%s" % hhmmss(p_args.java_timeout)]
    if p_args.no_optimizer:
        flags.append("--router.optimizer.enabled=false")
    return flags


def sweep_board(p_args, p_dsn):
    name = board_id(p_dsn)
    work = p_args.out / "work" / name
    work.mkdir(parents=True, exist_ok=True)
    flags = route_flags(p_args)
    rec = {"board": name, "dsn": str(p_dsn.relative_to(ROOT)), "java_timeout": p_args.java_timeout,
           "cpp_cap": p_args.cpp_cap, "date": datetime.datetime.now().isoformat(timespec="seconds")}

    java_ses = work / "java.ses"
    cmd = [str(p_args.java), "-Xmx2g", "-jar", str(p_args.jar), "-de", str(p_dsn), "-do", str(java_ses), "-dl",
           "--user_data_path=%s" % (work / "ud_java")] + flags
    code, wall, killed, rss = run_capped(cmd, work / "java.log", p_args.java_timeout + 60)
    wires, vias = count_wires_vias(java_ses)
    rec["java"] = {"exit": code, "wall_s": wall, "killed": killed, "rss_kb": rss, "wires": wires, "vias": vias,
                   "hit_cap": killed or wall >= p_args.java_timeout - 5, "ses": java_ses.exists(),
                   "log_counts": log_counts(work / "java.log", True)}

    if rec["java"]["hit_cap"] or rec["java"]["exit"] != 0:
        rec["java"]["drc"] = None   # not compared: no scoring needed
    else:
        rec["java"]["drc"] = drc(p_args, p_dsn, java_ses, work / "java_drc.json", work / "java_drc.log",
                                 work / "ud_drc")
    return run_cpp_side(p_args, p_dsn, rec)


def run_cpp_side(p_args, p_dsn, p_rec):
    """The C++ route of p_dsn, its Java DRC score and the verdict; p_rec already holds the Java side."""
    rec = p_rec
    name = board_id(p_dsn)
    work = p_args.out / "work" / name
    flags = route_flags(p_args)
    cpp_ses = work / "cpp.ses"
    cmd = [str(p_args.cpp), "-de", str(p_dsn), "-do", str(cpp_ses), "--user_data_path=%s" % (work / "ud_cpp")] + flags
    code, wall, killed, rss = run_capped(cmd, work / "cpp.log", p_args.cpp_cap)
    wires, vias = count_wires_vias(cpp_ses)
    rec["cpp"] = {"exit": code, "wall_s": wall, "killed": killed, "rss_kb": rss, "wires": wires, "vias": vias,
                  "ses": cpp_ses.exists(), "log_counts": log_counts(work / "cpp.log", False)}
    log_tail = (work / "cpp.log").read_text(errors="replace")[-4000:]
    rec["cpp"]["log_tail"] = "\n".join(log_tail.splitlines()[-6:])

    rec["cpp"]["drc"] = None
    if not (rec["java"]["hit_cap"] or rec["java"]["exit"] != 0):
        if rec["java"]["drc"] and "error" not in rec["java"]["drc"]:
            rec["cpp"]["drc"] = drc(p_args, p_dsn, cpp_ses, work / "cpp_drc.json", work / "cpp_drc.log",
                                    work / "ud_drc")
    java_ses = work / "java.ses"
    rec["identical"] = java_ses.exists() and cpp_ses.exists() and java_ses.read_bytes() == cpp_ses.read_bytes()
    rec["verdict"], rec["reasons"] = gate_q(rec)
    (p_args.out / "records" / (name + ".json")).write_text(json.dumps(rec, indent=1))
    return rec


def cmd_run(p_args):
    (p_args.out / "records").mkdir(parents=True, exist_ok=True)
    boards = [pathlib.Path(b).resolve() for b in p_args.boards] or sorted((ROOT / "tests/data").rglob("*.dsn"))
    todo = [b for b in boards if not (p_args.out / "records" / (board_id(b) + ".json")).exists()]
    print("e2e_sweep: %d boards, %d to run, %d workers" % (len(boards), len(todo), p_args.jobs), flush=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=p_args.jobs) as pool:
        futures = {pool.submit(sweep_board, p_args, b): b for b in todo}
        for done, future in enumerate(concurrent.futures.as_completed(futures), 1):
            board = futures[future]
            try:
                rec = future.result()
                print("[%d/%d] %s: %s %s" % (done, len(todo), rec["board"], rec["verdict"], "; ".join(rec["reasons"])),
                      flush=True)
            except Exception as error:  # a broken board must not stop the sweep
                print("[%d/%d] %s: sweep error %r" % (done, len(todo), board_id(board), error), flush=True)


def cmd_rerun_cpp(p_args):
    """Route every recorded board again with the current C++ binary; the Java side of each record is kept."""
    paths = sorted((p_args.out / "records").glob("*.json"))
    if p_args.boards:
        wanted = {board_id(pathlib.Path(b).resolve()) for b in p_args.boards}
        paths = [p for p in paths if p.name[:-len(".json")] in wanted]
    print("e2e_sweep: re-running the C++ side of %d boards, %d workers" % (len(paths), p_args.jobs), flush=True)

    def one(p_path):
        rec = json.loads(p_path.read_text())
        rec["cpp_previous"] = {k: rec["cpp"].get(k) for k in ("wires", "vias", "wall_s", "drc", "log_counts")}
        rec["verdict_previous"] = rec.get("verdict")
        rec["cpp_rerun_date"] = datetime.datetime.now().isoformat(timespec="seconds")
        return run_cpp_side(p_args, (ROOT / rec["dsn"]).resolve(), rec)

    with concurrent.futures.ThreadPoolExecutor(max_workers=p_args.jobs) as pool:
        futures = {pool.submit(one, p): p for p in paths}
        for done, future in enumerate(concurrent.futures.as_completed(futures), 1):
            try:
                rec = future.result()
                print("[%d/%d] %s: %s (was %s) %s" % (done, len(paths), rec["board"], rec["verdict"],
                                                      rec["verdict_previous"], "; ".join(rec["reasons"])), flush=True)
            except Exception as error:
                print("[%d/%d] %s: sweep error %r" % (done, len(paths), futures[future].stem, error), flush=True)


def fmt(p_value):
    return "-" if p_value is None else str(p_value)


def cmd_render(p_args):
    records = [json.loads(p.read_text()) for p in sorted((p_args.out / "records").glob("*.json"))]
    order = {"cpp-crash": 0, "cpp-hang": 1, "cpp-timeout": 2, "fail": 3, "java-error": 4, "not-compared": 5,
             "pass": 6}
    records.sort(key=lambda r: (order.get(r["verdict"], 9), r["board"].lower()))
    counts = {}
    for r in records:
        counts[r["verdict"]] = counts.get(r["verdict"], 0) + 1
    lines = [BEGIN, "", "## T610 sweep: C++ vs Java 2.1 on every DSN", "",
             "Generated by `tools/e2e_sweep.py` on %s. Both sides: `-mt 1 -mp 100 --router.job_timeout=%s`; the C++ "
             "is killed if it still runs after %d s. Unconnected items and violations "
             "come from the Java 2.1 `-drc` scorer on each SES (* = the routers' own log counts: the DRC did not finish "
             "within %d s). Gate Q: C++ unconnected <= Java, 0 violations, wires "
             "and vias within +-10 %%. Load parity for all 117 DSNs is the `DsnReaderJavaOracle` ctest." % (
                 datetime.date.today().isoformat(), hhmmss(records[0]["java_timeout"]) if records else "-",
                 records[0]["cpp_cap"] if records else 0, p_args.drc_cap),
             "",
             "Summary: " + ", ".join("%s %d" % (k, counts[k]) for k in sorted(counts, key=lambda k: order.get(k, 9))),
             "",
             "Byte-identical SES: %d of the %d compared boards (pass or fail); %d of the fails are identical to Java and fail "
             "only because Java's route has the same violations." % (
                 sum(bool(r.get("identical")) for r in records if r["verdict"] in ("pass", "fail")),
                 sum(r["verdict"] in ("pass", "fail") for r in records),
                 sum(bool(r.get("identical")) for r in records if r["verdict"] == "fail")),
             "",
             "| Board | Verdict | Java s | C++ s | Same SES | Java unconn. | C++ unconn. | Java viol. | C++ viol. | Java wires | C++ wires "
             "| Java vias | C++ vias | Reasons |",
             "|---|---|---|---|---|---|---|---|---|---|---|---|---|---|"]
    for r in records:
        j, c = r["java"], r["cpp"]
        jd, cd = dict(j.get("drc") or {}), dict(c.get("drc") or {})
        if r.get("score_source") == "self-reported":
            jd = {"unconnected": "%s*" % fmt(j["log_counts"][0])}
            cd = {"unconnected": "%s*" % fmt(c["log_counts"][0]), "violations": "%s*" % fmt(c["log_counts"][1])}
        lines.append("| %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s |" % (
            r["board"], r["verdict"], j["wall_s"], c["wall_s"], "yes" if r.get("identical") else "no",
            fmt(jd.get("unconnected")), fmt(cd.get("unconnected")), fmt(jd.get("violations")), fmt(cd.get("violations")), fmt(j["wires"]), fmt(c["wires"]), fmt(j["vias"]), fmt(c["vias"]),
            "; ".join(r["reasons"])))
    lines += ["", END]
    block = "\n".join(lines)
    status = pathlib.Path(p_args.status)
    text = status.read_text()
    if BEGIN in text and END in text:
        text = text[:text.index(BEGIN)] + block + text[text.index(END) + len(END):]
    else:
        text = text.rstrip("\n") + "\n\n" + block + "\n"
    status.write_text(text)
    print("e2e_sweep: %d rows -> %s (%s)" % (len(records), status, counts))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=["run", "render", "rerun-cpp"])
    parser.add_argument("boards", nargs="*")
    parser.add_argument("--out", type=pathlib.Path, default=ROOT / "e2e_sweep_out")
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--java-timeout", type=int, default=60)
    parser.add_argument("--max-passes", type=int, default=100, help="autorouter passes of both routers (-mp)")
    parser.add_argument("--no-optimizer", action="store_true", help="switch the route optimizer of both routers off")
    parser.add_argument("--drc-cap", type=int, default=120, help="outer kill for one Java -drc run")
    parser.add_argument("--cpp-cap", type=int, default=0, help="outer kill for the C++ (default: job timeout + 120)")
    parser.add_argument("--cpp", type=pathlib.Path, default=ROOT / "build/freerouting")
    parser.add_argument("--jar", type=pathlib.Path, default=pathlib.Path(os.environ.get("FREEROUTING_JAR", DEFAULT_JAR)))
    parser.add_argument("--java", type=pathlib.Path, default=pathlib.Path(os.environ.get("JAVA_BIN", DEFAULT_JAVA)))
    parser.add_argument("--status", default=str(ROOT / "docs/migration/E2E_STATUS.md"))
    args = parser.parse_intermixed_args()
    args.out = args.out.resolve()
    if args.cpp_cap <= 0:
        args.cpp_cap = args.java_timeout + 120
    if args.command == "run":
        for tool in (args.cpp, args.jar, args.java):
            if not tool.exists():
                sys.exit("e2e_sweep: missing %s" % tool)
        cmd_run(args)
    elif args.command == "rerun-cpp":
        for tool in (args.cpp, args.jar, args.java):
            if not tool.exists():
                sys.exit("e2e_sweep: missing %s" % tool)
        cmd_rerun_cpp(args)
    else:
        cmd_render(args)


if __name__ == "__main__":
    main()
