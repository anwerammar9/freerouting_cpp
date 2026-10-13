"""HTML and Markdown output for the Java -> C++ review site.

Layout mirrors the Java package tree, so ``board.trace.PolylineTrace`` lands at
``board/trace/PolylineTrace.html`` under a per-module index. The localStorage
key for a review mark stays the dotted class name, independent of where the page
is written, so rearranging the output never loses a mark.
"""

from __future__ import annotations

import html
import json
import os
import shutil
from datetime import datetime, timezone

from .highlight import numbered
from .model import MARKER_PATTERNS, Pair

STATUS_ORDER = ["ported", "header_only", "partial", "pending", "out_of_scope"]


def _esc(value) -> str:
    return html.escape(str(value))


def _pct(value: float | None) -> str:
    return "-" if value is None else f"{round(value * 100)}%"


CSS = """
:root {
  color-scheme: light dark;
  --bg: #fbfbfd; --panel: #ffffff; --ink: #1a1c22; --dim: #666b78;
  --line: #e2e4ea; --accent: #2f6fd0; --accent-soft: #e8f0fd;
  --ok: #1a7f52; --warn: #a9690a; --bad: #b3341f; --chip: #f1f2f6;
  --kw: #0f62c4; --str: #0a7a52; --com: #74798a; --num: #a8430f; --typ: #6b3fa0; --pre: #a9690a;
}
@media (prefers-color-scheme: dark) {
  :root:not([data-theme="light"]) {
    --bg: #15171c; --panel: #1b1e24; --ink: #e6e8ee; --dim: #9aa0ae;
    --line: #2c313a; --accent: #6aa3f0; --accent-soft: #1e2a3d;
    --ok: #51c08a; --warn: #d9a44a; --bad: #e8705a; --chip: #262a33;
    --kw: #7fb0f5; --str: #7bd3a6; --com: #868c9c; --num: #e0966b; --typ: #c0a0e8; --pre: #d9a44a;
  }
}
:root[data-theme="dark"] {
  --bg: #15171c; --panel: #1b1e24; --ink: #e6e8ee; --dim: #9aa0ae;
  --line: #2c313a; --accent: #6aa3f0; --accent-soft: #1e2a3d;
  --ok: #51c08a; --warn: #d9a44a; --bad: #e8705a; --chip: #262a33;
  --kw: #7fb0f5; --str: #7bd3a6; --com: #868c9c; --num: #e0966b; --typ: #c0a0e8; --pre: #d9a44a;
}
* { box-sizing: border-box; }
body {
  margin: 0; background: var(--bg); color: var(--ink);
  font: 14px/1.5 ui-sans-serif, system-ui, -apple-system, "Segoe UI", Roboto, sans-serif;
}
a { color: var(--accent); text-decoration: none; }
a:hover { text-decoration: underline; }
header.top {
  position: sticky; top: 0; z-index: 10; background: var(--panel);
  border-bottom: 1px solid var(--line); padding: 10px 16px;
}
.wrap { max-width: 1680px; margin: 0 auto; padding: 0 16px; }
h1 { font-size: 17px; margin: 0 0 2px; letter-spacing: -0.01em; }
h2 { font-size: 14px; margin: 22px 0 8px; text-transform: uppercase; letter-spacing: .06em; color: var(--dim); }
.sub { color: var(--dim); font-size: 12px; }
.tiles { display: flex; flex-wrap: wrap; gap: 8px; margin: 14px 0; }
.tile { background: var(--panel); border: 1px solid var(--line); border-radius: 8px; padding: 8px 12px; min-width: 92px; }
.tile b { display: block; font-size: 19px; font-variant-numeric: tabular-nums; }
.tile span { color: var(--dim); font-size: 11px; text-transform: uppercase; letter-spacing: .05em; }
.controls { display: flex; flex-wrap: wrap; gap: 8px; align-items: center; margin: 10px 0 14px; }
input[type=search], select, textarea, button {
  font: inherit; color: var(--ink); background: var(--panel);
  border: 1px solid var(--line); border-radius: 6px; padding: 6px 9px;
}
input[type=search] { min-width: 230px; }
button { cursor: pointer; }
button:hover { border-color: var(--accent); }
button.on { background: var(--accent-soft); border-color: var(--accent); }
table { width: 100%; border-collapse: collapse; background: var(--panel); border: 1px solid var(--line); border-radius: 8px; }
th, td { text-align: left; padding: 7px 10px; border-bottom: 1px solid var(--line); vertical-align: top; }
th { position: sticky; top: 52px; background: var(--panel); font-size: 11px; text-transform: uppercase;
     letter-spacing: .05em; color: var(--dim); cursor: pointer; white-space: nowrap; z-index: 5; }
tbody tr:hover { background: var(--accent-soft); }
td.num { text-align: right; font-variant-numeric: tabular-nums; white-space: nowrap; }
.pkg { color: var(--dim); font-size: 12px; }
.badge { display: inline-block; padding: 1px 7px; border-radius: 10px; font-size: 11px;
         background: var(--chip); color: var(--dim); white-space: nowrap; }
.badge.ported { color: var(--ok); } .badge.pending { color: var(--warn); }
.badge.partial { color: var(--warn); } .badge.out_of_scope { color: var(--dim); }
.chip { display: inline-block; padding: 1px 6px; border-radius: 10px; font-size: 11px;
        background: var(--chip); margin: 0 3px 2px 0; white-space: nowrap; }
.chip.divergence, .chip.not-ported { color: var(--bad); }
.chip.todo, .chip.interim { color: var(--warn); }
.chip.parity { color: var(--accent); }
.flag { color: var(--bad); font-size: 12px; }
.bar { display: inline-block; width: 54px; height: 7px; border-radius: 4px; background: var(--chip); overflow: hidden; vertical-align: middle; }
.bar i { display: block; height: 100%; background: var(--ok); }
.bar i.low { background: var(--bad); } .bar i.mid { background: var(--warn); }
.state { font-size: 11px; }
.state.reviewed { color: var(--ok); } .state.flagged { color: var(--bad); }

/* pair page */
.meta { display: flex; flex-wrap: wrap; gap: 6px 18px; margin: 12px 0; font-size: 12.5px; color: var(--dim); }
.meta b { color: var(--ink); font-weight: 600; }
.panes { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; align-items: start; }
.pane { background: var(--panel); border: 1px solid var(--line); border-radius: 8px; overflow: hidden; min-width: 0; }
.pane > header { display: flex; flex-wrap: wrap; gap: 8px; align-items: baseline;
                 padding: 7px 10px; border-bottom: 1px solid var(--line); font-size: 12px; }
.pane > header .path { font-family: ui-monospace, SFMono-Regular, Menlo, Consolas, monospace; }
.scroll { max-height: 78vh; overflow: auto; }
.tabs { display: flex; gap: 4px; padding: 6px 8px 0; flex-wrap: wrap; }
.tabs button { border-radius: 6px 6px 0 0; border-bottom-color: transparent; font-size: 12px; padding: 4px 9px; }
pre.code { margin: 0; padding: 8px 0; font: 12px/1.5 ui-monospace, SFMono-Regular, Menlo, Consolas, monospace; }
.ln { display: inline-block; width: 4.2em; padding-right: .9em; text-align: right; color: var(--dim);
      user-select: none; border-right: 1px solid var(--line); margin-right: .8em; }
.ln a { color: inherit; }
.lt { white-space: pre; }
.lt:target, .ln:target + .lt, .lt.hit { background: var(--accent-soft); }
.code .k { color: var(--kw); } .code .s { color: var(--str); } .code .c { color: var(--com); font-style: italic; }
.code .n { color: var(--num); } .code .t { color: var(--typ); } .code .p { color: var(--pre); }
.code .a { color: var(--typ); }
.review { background: var(--panel); border: 1px solid var(--line); border-radius: 8px; padding: 10px 12px; margin: 12px 0; }
.review textarea { width: 100%; min-height: 64px; resize: vertical; margin-top: 8px; }
ul.notes { margin: 6px 0 0; padding-left: 18px; font-size: 12.5px; color: var(--dim); }
ul.markers { margin: 6px 0 0; padding-left: 0; list-style: none; font-size: 12.5px; }
ul.markers li { padding: 3px 0; border-bottom: 1px solid var(--line); }
ul.markers code { font-size: 12px; color: var(--dim); }
.nav { display: flex; gap: 10px; align-items: center; font-size: 12.5px; }
@media (max-width: 1000px) { .panes { grid-template-columns: 1fr; } .scroll { max-height: 60vh; } }

/* module overview */
.mods { display: grid; grid-template-columns: repeat(auto-fill, minmax(260px, 1fr)); gap: 10px; }
.mod { display: block; background: var(--panel); border: 1px solid var(--line); border-radius: 8px;
       padding: 11px 13px; color: inherit; }
.mod:hover { border-color: var(--accent); text-decoration: none; }
.mod h3 { margin: 0 0 6px; font-size: 15px; display: flex; justify-content: space-between; gap: 8px; }
.mod h3 small { color: var(--dim); font-weight: 400; font-size: 12px; }
.mod dl { display: grid; grid-template-columns: auto 1fr; gap: 1px 10px; margin: 0; font-size: 12.5px; }
.mod dt { color: var(--dim); } .mod dd { margin: 0; font-variant-numeric: tabular-nums; }
.prog { height: 6px; border-radius: 3px; background: var(--chip); overflow: hidden; margin: 8px 0 2px; }
.prog i { display: block; height: 100%; background: var(--ok); width: 0; }
tr.group td { background: var(--bg); font-size: 11px; text-transform: uppercase;
              letter-spacing: .06em; color: var(--dim); font-weight: 600; }
.crumbs { display: flex; gap: 6px; align-items: center; font-size: 12.5px; color: var(--dim); flex-wrap: wrap; }
"""

REVIEW_JS = """
const STORE = 'fr-review:';
function load(slug) {
  try { return JSON.parse(localStorage.getItem(STORE + slug)) || {}; }
  catch (e) { return {}; }
}
function save(slug, data) {
  try {
    if (!data.state && !data.note) localStorage.removeItem(STORE + slug);
    else localStorage.setItem(STORE + slug, JSON.stringify(data));
  } catch (e) { /* private window or blocked storage: review state is a convenience only */ }
}
function allSaved() {
  const out = {};
  try {
    for (let i = 0; i < localStorage.length; i++) {
      const key = localStorage.key(i);
      if (key && key.startsWith(STORE)) out[key.slice(STORE.length)] = load(key.slice(STORE.length));
    }
  } catch (e) { /* ignore */ }
  return out;
}
function download(name, text) {
  const blob = new Blob([text], {type: 'text/markdown'});
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url; a.download = name; a.click();
  URL.revokeObjectURL(url);
}
"""




def _marker_chips(pair: Pair) -> str:
    counts = pair.marker_counts()
    return "".join(f'<span class="chip {k}">{k} {counts[k]}</span>' for k in sorted(counts))


def _bar(value: float | None, invert_at: float = 0.7, title: str = "") -> str:
    if value is None:
        return '<span class="sub">-</span>'
    width = min(100, round(value * 100))
    cls = "" if value >= invert_at else ("mid" if value >= invert_at * 0.7 else "low")
    label = title or _pct(value)
    return f'<span class="bar" title="{_esc(label)}"><i class="{cls}" style="width:{width}%"></i></span>'


def _size_title(pair: Pair) -> str:
    if pair.ratio is None:
        return ""
    if pair.shares_cpp_with:
        return (f"{pair.cpp_lines} C++ lines vs {pair.group_java_lines} Java lines across "
                f"{len(pair.shares_cpp_with) + 1} classes sharing this file ({_pct(pair.ratio)})")
    return f"{pair.cpp_lines} C++ lines vs {pair.java_lines} Java lines ({_pct(pair.ratio)})"


def _up(depth: int) -> str:
    return "../" * depth


def _row(pair: Pair, href: str) -> str:
    flags = pair.review_flags()
    return (
        '<tr data-slug="{slug}" data-status="{status}" data-flagged="{fl}" data-text="{text}" '
        'data-ratio="{ratio}" data-cov="{cov}" data-java="{jl}" data-cpp="{cl}" '
        'data-shared="{shared}" data-markers="{mk}" data-module="{mod}">'
        '<td><a href="{href}">{cls}</a><div class="pkg">{pkg}</div></td>'
        '<td><span class="badge {status}">{status}</span></td>'
        '<td class="num">{jl}</td><td class="num">{cl}</td><td class="num">{shared}</td>'
        '<td>{ratio_bar}</td><td>{cov_bar}</td><td>{chips}</td><td>{test}</td>'
        '<td>{flagtext}</td><td class="state" data-state-cell="1"></td></tr>'
    ).format(
        slug=_esc(pair.slug), status=_esc(pair.status), fl="1" if flags else "0",
        text=_esc(f"{pair.java_package} {pair.java_class} {pair.cpp_class} "
                  + " ".join(f.path for f in pair.cpp)).lower(),
        ratio="" if pair.ratio is None else f"{pair.ratio:.4f}",
        cov="" if pair.method_coverage is None else f"{pair.method_coverage:.4f}",
        jl=pair.java_lines, cl=pair.cpp_lines,
        shared=(len(pair.shares_cpp_with) + 1) if pair.shares_cpp_with else "",
        mk=len(pair.markers), mod=_esc(pair.module), href=_esc(href),
        cls=_esc(pair.java_class), pkg=_esc(pair.java_package or "(root)"),
        ratio_bar=_bar(pair.ratio, 0.8, _size_title(pair)),
        cov_bar=_bar(pair.method_coverage), chips=_marker_chips(pair),
        test=('<span class="badge ported">own</span>' if pair.own_test
              else ('<span class="badge">%d nearby</span>' % len(pair.neighbour_tests)
                    if pair.neighbour_tests else '<span class="sub">-</span>')),
        flagtext='<span class="flag">' + _esc("; ".join(flags)) + "</span>" if flags else "",
    )


COLUMN_HELP = ("""<p class="sub"><b>j</b> and <b>c</b> are code lines (blank and comment-only lines
dropped). <b>in file</b> is how many Java classes the port folded into one C++ file; when it is set,
<b>size</b> compares the file against all of them together, so it will not match c/j. <b>size</b> is
C++ lines per Java line. <b>methods</b> is the share of Java method names that appear in the C++ in
snake_case &mdash; pure name matching, so it says nothing about behaviour. Both are hints about where
to look, not verdicts. Click a column head to sort. Review marks live in this browser only.</p>""")


TABLE_HEAD = """<table id="t"><thead><tr>
  <th data-sort="text">class</th><th data-sort="status">status</th>
  <th data-sort="java" class="num">j</th><th data-sort="cpp" class="num">c</th>
  <th data-sort="shared" class="num">in file</th><th data-sort="ratio">size</th>
  <th data-sort="cov">methods</th><th data-sort="markers">port notes</th>
  <th>test</th><th>worth a look</th><th>you</th>
</tr></thead><tbody>"""


TABLE_JS = """
const rows = Array.from(document.querySelectorAll('#t tbody tr'));
const groups = Array.from(document.querySelectorAll('#t tbody tr.group'));
const state = { q: '', statuses: new Set(), onlyFlagged: false, hideDone: false, sort: null, dir: 1 };
let saved = allSaved();

function paintStates() {
  let done = 0;
  for (const row of rows) {
    const entry = saved[row.dataset.slug] || {};
    const cell = row.querySelector('[data-state-cell]');
    if (!cell) continue;
    cell.className = 'state ' + (entry.state || '');
    cell.textContent = entry.state === 'reviewed' ? 'reviewed'
                     : entry.state === 'flagged' ? 'flagged'
                     : (entry.note ? 'noted' : '');
    if (entry.state === 'reviewed') done++;
  }
  const counter = document.getElementById('doneCount');
  if (counter) counter.textContent = done;
}

function apply() {
  let shown = 0;
  for (const row of rows) {
    const entry = saved[row.dataset.slug] || {};
    let ok = true;
    if (state.q && !row.dataset.text.includes(state.q)) ok = false;
    if (ok && state.statuses.size && !state.statuses.has(row.dataset.status)) ok = false;
    if (ok && state.onlyFlagged && row.dataset.flagged !== '1') ok = false;
    if (ok && state.hideDone && entry.state === 'reviewed') ok = false;
    row.hidden = !ok;
    if (ok) shown++;
  }
  // A group header is pointless once every row under it is filtered away.
  for (const header of groups) {
    let any = false;
    for (let node = header.nextElementSibling; node && !node.classList.contains('group');
         node = node.nextElementSibling) {
      if (!node.hidden) { any = true; break; }
    }
    header.hidden = !any;
  }
  const label = document.getElementById('shown');
  if (label) label.textContent = shown + ' of ' + rows.filter(r => !r.classList.contains('group')).length + ' shown';
}

const search = document.getElementById('q');
if (search) search.addEventListener('input', e => { state.q = e.target.value.trim().toLowerCase(); apply(); });
for (const button of document.querySelectorAll('[data-status]')) {
  button.addEventListener('click', () => {
    const value = button.dataset.status;
    if (state.statuses.has(value)) state.statuses.delete(value); else state.statuses.add(value);
    button.classList.toggle('on'); apply();
  });
}
for (const [id, key] of [['onlyFlagged', 'onlyFlagged'], ['hideDone', 'hideDone']]) {
  const button = document.getElementById(id);
  if (!button) continue;
  button.addEventListener('click', () => { state[key] = !state[key]; button.classList.toggle('on'); apply(); });
}
for (const head of document.querySelectorAll('th[data-sort]')) {
  head.addEventListener('click', () => {
    const key = head.dataset.sort;
    state.dir = state.sort === key ? -state.dir : 1;
    state.sort = key;
    const body = document.querySelector('#t tbody');
    const numeric = ['java', 'cpp', 'shared', 'ratio', 'cov', 'markers'].includes(key);
    // Sorting dissolves the grouping, so the headers go away for good.
    for (const header of groups) header.remove();
    groups.length = 0;
    const sortable = rows.filter(r => !r.classList.contains('group'));
    sortable.sort((a, b) => {
      let x = a.dataset[key] ?? '', y = b.dataset[key] ?? '';
      if (numeric) {
        x = x === '' ? -1 : parseFloat(x); y = y === '' ? -1 : parseFloat(y);
        return (x - y) * state.dir;
      }
      return String(x).localeCompare(String(y)) * state.dir;
    });
    for (const row of sortable) body.appendChild(row);
  });
}
window.addEventListener('focus', () => { saved = allSaved(); paintStates(); apply(); });
paintStates(); apply();
"""


EXPORT_JS = r"""
const exportButton = document.getElementById('export');
if (exportButton) exportButton.addEventListener('click', () => {
  const marks = allSaved();
  const lines = ['# Port review notes', '', 'Generated ' + new Date().toISOString(), ''];
  const slugs = Object.keys(marks).sort();
  for (const group of ['flagged', 'reviewed', 'noted']) {
    const picked = slugs.filter(s => group === 'noted'
      ? (!marks[s].state && marks[s].note) : marks[s].state === group);
    if (!picked.length) continue;
    lines.push('## ' + group + ' (' + picked.length + ')', '');
    for (const slug of picked) {
      const entry = marks[slug];
      lines.push('- **' + slug + '**' + (entry.note ? ' - ' + entry.note.replace(/\n/g, ' ') : ''));
    }
    lines.push('');
  }
  if (slugs.length === 0) lines.push('_Nothing marked yet._');
  download('port-review-notes.md', lines.join('\n'));
});
"""


def _page(title: str, depth: int, header: str, main: str, script: str) -> str:
    return f"""<!doctype html>
<html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>{_esc(title)}</title>
<style>{CSS}</style>
</head><body>
<header class="top"><div class="wrap">{header}</div></header>
<main class="wrap">{main}</main>
<script>{REVIEW_JS}
const THEME_LINK = document.getElementById('theme');
if (THEME_LINK) THEME_LINK.addEventListener('click', event => {{
  event.preventDefault();
  const root = document.documentElement;
  root.setAttribute('data-theme', root.getAttribute('data-theme') === 'dark' ? 'light' : 'dark');
}});
{script}
</script>
</body></html>
"""


def _controls(status_counts: dict) -> str:
    buttons = "".join(
        f'<button data-status="{s}">{s} {status_counts[s]}</button>'
        for s in STATUS_ORDER if status_counts.get(s)
    )
    return f"""<div class="controls">
  <input type="search" id="q" placeholder="filter by class, package or path">
  {buttons}
  <button id="onlyFlagged">only worth a look</button>
  <button id="hideDone">hide reviewed</button>
  <button id="export">export my notes</button>
  <span class="sub" id="shown"></span>
</div>"""


def render_overview(pairs: list[Pair], meta: dict) -> str:
    by_module: dict[str, list[Pair]] = {}
    for pair in pairs:
        by_module.setdefault(pair.module, []).append(pair)

    cards = []
    for module in sorted(by_module, key=lambda m: (-len(by_module[m]), m)):
        group = by_module[module]
        directory = group[0].module_dir
        doc = group[0].module_doc
        flagged = sum(1 for p in group if p.review_flags())
        markers = sum(len(p.markers) for p in group)
        java = sum(p.java_lines for p in group)
        cpp = sum(p.cpp_lines for p in group)
        cards.append(f"""<a class="mod" href="{_esc(directory)}/index.html" data-module="{_esc(module)}">
  <h3>{_esc(module)} <small>{len(group)} classes</small></h3>
  <dl>
    <dt>with C++</dt><dd>{sum(1 for p in group if p.cpp)}</dd>
    <dt>worth a look</dt><dd>{flagged or "-"}</dd>
    <dt>port notes</dt><dd>{markers or "-"}</dd>
    <dt>lines</dt><dd>{java} Java / {cpp} C++</dd>
  </dl>
  <div class="prog"><i data-prog="{_esc(module)}"></i></div>
  <div class="sub"><span data-done="{_esc(module)}">0</span> of {len(group)} reviewed{
    f' &middot; {_esc(doc)}' if doc else ''}</div>
</a>""")

    status_counts = {s: sum(1 for p in pairs if p.status == s) for s in STATUS_ORDER}
    flagged = sum(1 for p in pairs if p.review_flags())
    module_slugs = {
        module: [p.slug for p in group] for module, group in by_module.items()
    }

    header = f"""<h1>Freerouting Java &rarr; C++ port review</h1>
<div class="sub">{len(pairs)} class pairs in {len(by_module)} modules &middot; generated
  {_esc(meta['generated'])} &middot; {_esc(meta['commit'])} on {_esc(meta['branch'])}
  &middot; <a href="#" id="theme">toggle theme</a></div>"""

    main = f"""<div class="tiles">
  <div class="tile"><b>{len(pairs)}</b><span>pairs</span></div>
  <div class="tile"><b>{sum(1 for p in pairs if p.cpp)}</b><span>with C++</span></div>
  <div class="tile"><b>{status_counts['ported']}</b><span>ported</span></div>
  <div class="tile"><b>{status_counts['pending']}</b><span>pending</span></div>
  <div class="tile"><b>{flagged}</b><span>worth a look</span></div>
  <div class="tile"><b>{sum(len(p.markers) for p in pairs)}</b><span>port notes</span></div>
  <div class="tile"><b id="doneCount">0</b><span>you reviewed</span></div>
</div>
<div class="controls">
  <a href="all.html"><button>all {len(pairs)} classes in one table</button></a>
  <a href="worklist.html"><button>worth a look ({flagged})</button></a>
  <button id="export">export my notes</button>
</div>
<h2>Modules</h2>
<div class="mods">{''.join(cards)}</div>
<p class="sub" style="margin:18px 0 40px">Each module folder mirrors the Java package tree, so
<code>board.trace.PolylineTrace</code> is at <code>board/trace/PolylineTrace.html</code>. Module names
follow the Java top-level package and the matching <code>docs/migration/MIGRATION_*.md</code>; the one
rename is Java <code>io.specctra</code>, which the port keeps under
<code>src/designforms/specctra</code>.</p>"""

    script = f"""
const MODULES = {json.dumps(module_slugs)};
function paintProgress() {{
  const marks = allSaved();
  let total = 0;
  for (const [module, slugs] of Object.entries(MODULES)) {{
    const done = slugs.filter(s => (marks[s] || {{}}).state === 'reviewed').length;
    total += done;
    const label = document.querySelector('[data-done="' + module + '"]');
    if (label) label.textContent = done;
    const bar = document.querySelector('[data-prog="' + module + '"]');
    if (bar) bar.style.width = (slugs.length ? (100 * done / slugs.length) : 0) + '%';
  }}
  document.getElementById('doneCount').textContent = total;
}}
window.addEventListener('focus', paintProgress);
paintProgress();
{EXPORT_JS}"""
    return _page("Freerouting port review", 0, header, main, script)


def render_listing(title: str, subtitle: str, pairs: list[Pair], meta: dict, from_dir: str,
                   group_key, intro: str = "") -> str:
    """``from_dir`` is the directory the page is written to, relative to the
    site root ("" for a top-level page), so pair links stay relative to it."""
    depth = len(from_dir.split("/")) if from_dir else 0
    body_rows = []
    last_group = object()
    for pair in pairs:
        group = group_key(pair)
        if group != last_group:
            last_group = group
            if group:
                body_rows.append(f'<tr class="group"><td colspan="11">{_esc(group)}</td></tr>')
        href = os.path.relpath(pair.out_path, from_dir) if from_dir else pair.out_path
        body_rows.append(_row(pair, href))

    status_counts = {s: sum(1 for p in pairs if p.status == s) for s in STATUS_ORDER}
    crumbs = ['<a href="%sindex.html">all modules</a>' % _up(depth)] if depth else []
    header = (f"<h1>{_esc(title)}</h1>"
              f'<div class="crumbs">{" &middot; ".join(crumbs)}'
              f'{" &middot; " if crumbs else ""}<span>{_esc(subtitle)}</span>'
              f' &middot; <a href="#" id="theme">toggle theme</a></div>')
    main = (f"{intro}{_controls(status_counts)}{COLUMN_HELP}"
            f"{TABLE_HEAD}{''.join(body_rows)}</tbody></table>"
            f'<p class="sub" style="margin:14px 0 40px">Sorting removes the grouping.</p>')
    return _page(title, depth, header, main, TABLE_JS + EXPORT_JS)


def render_pair(pair: Pair, previous: Pair | None, nxt: Pair | None, meta: dict) -> str:
    depth = pair.out_path.count("/")
    from_dir = os.path.dirname(pair.out_path)
    java_pane = (
        f'<div class="pane"><header><span class="path">{_esc(pair.java.path)}</span>'
        f'<span class="sub">{pair.java.code_lines} code lines</span></header>'
        f'<div class="scroll">{numbered(pair.java.text, "java", "j")}</div></div>'
        if pair.java else '<div class="pane"><header>no Java file</header></div>'
    )

    tabs, panels = [], []
    for index, source in enumerate(pair.cpp):
        active = " on" if index == 0 else ""
        label = {"header": "header", "impl": ".cpp", "test": "test"}.get(source.role, source.role)
        tabs.append(f'<button class="tab{active}" data-tab="{index}">{label}'
                    f' <span class="sub">{source.code_lines}</span></button>')
        panels.append(f'<div class="tabpanel" data-panel="{index}"{"" if index == 0 else " hidden"}>'
                      f'<div class="scroll">{numbered(source.text, "cpp", f"c{index}_")}</div></div>')
    cpp_pane = (
        '<div class="pane"><div class="tabs">' + "".join(tabs) + "</div>"
        + '<header><span class="path" id="cppPath">' + _esc(pair.cpp[0].path) + "</span></header>"
        + "".join(panels) + "</div>"
        if pair.cpp else
        '<div class="pane"><header>no C++ file found</header>'
        '<div style="padding:12px" class="sub">The class map has no C++ header for this class, and no '
        'header under <code>src/</code> carries its name. That is expected for a Java helper whose logic '
        'was folded into another C++ class &mdash; check the reason below and the module doc before '
        'calling it a gap.</div></div>'
    )

    marker_items = "".join(
        f'<li><span class="chip {m.kind}">{m.kind}</span> '
        f'<a href="#" data-goto="{_esc(m.path)}:{m.line}">{_esc(m.path)}:{m.line}</a><br>'
        f"<code>{_esc(m.text)}</code></li>" for m in pair.markers
    )

    missing = ""
    if pair.missing_methods:
        shown = ", ".join(_esc(name) for name in pair.missing_methods[:40])
        more = f" and {len(pair.missing_methods) - 40} more" if len(pair.missing_methods) > 40 else ""
        missing = (f'<h2>Java methods with no same-named C++ function ({len(pair.missing_methods)} '
                   f'of {pair.total_methods})</h2><p class="sub">Name matching only. A method can be '
                   f'renamed, inlined, folded into a neighbour class or legitimately dropped &mdash; this '
                   f'is a place to start looking, not a defect list.</p><p><code>{shown}{more}</code></p>')

    notes = "".join(f"<li>{_esc(note)}</li>" for note in pair.notes)
    if pair.shares_cpp_with:
        notes += ('<li>This C++ file also hosts: ' + _esc(", ".join(pair.shares_cpp_with))
                  + '. The size figure compares the file against all of them together.</li>')
    if pair.neighbour_tests:
        links = ", ".join(f"<code>{_esc(t)}</code>" for t in pair.neighbour_tests[:12])
        notes += f"<li>Tests that include this header but are named for another class: {links}</li>"

    flags = pair.review_flags()
    flag_html = ('<h2>Worth a look</h2><ul class="notes">'
                 + "".join(f'<li class="flag">{_esc(f)}</li>' for f in flags) + "</ul>"
                 if flags else "")

    crumbs = [f'<a href="{_up(depth)}index.html">all modules</a>',
              f'<a href="{os.path.relpath(pair.module_dir + "/index.html", from_dir)}">{_esc(pair.module)}</a>']
    if pair.subpackage:
        crumbs.append(f"<span>{_esc(pair.subpackage)}</span>")
    nav = []
    if previous:
        nav.append(f'<a href="{_esc(os.path.relpath(previous.out_path, from_dir))}">&larr; '
                   f'{_esc(previous.java_class)}</a>')
    if nxt:
        nav.append(f'<a href="{_esc(os.path.relpath(nxt.out_path, from_dir))}">'
                   f'{_esc(nxt.java_class)} &rarr;</a>')

    header = (f'<h1>{_esc(pair.java_class)} <span class="badge {_esc(pair.status)}">'
              f'{_esc(pair.status)}</span></h1>'
              f'<div class="crumbs">{" / ".join(crumbs)}'
              f'{" &middot; " + " &middot; ".join(nav) if nav else ""}'
              f' &middot; <a href="#" id="theme">toggle theme</a></div>')

    doc_note = ""
    if pair.module_doc:
        doc_note = (f'<span>module doc <b>docs/migration/{_esc(pair.module_doc)}</b></span>')

    main = f"""<div class="meta">
  <span>package <b>{_esc(pair.java_package or "(root)")}</b></span>
  <span>Java <b>{pair.java_lines}</b> lines</span>
  <span>C++ <b>{pair.cpp_lines}</b> lines</span>
  <span>size <b>{_pct(pair.ratio)}</b></span>
  <span>method names found <b>{_pct(pair.method_coverage)}</b></span>
  <span>C++ side <b>{_esc(pair.resolution)}</b></span>
  {f"<span>class map reason <b>{_esc(pair.reason)}</b></span>" if pair.reason else ""}
  {doc_note}
</div>
{f'<ul class="notes">{notes}</ul>' if notes else ""}
{flag_html}
{f"<h2>Port notes in the C++ ({len(pair.markers)})</h2><ul class='markers'>{marker_items}</ul>" if marker_items else ""}
{missing}
<div class="review">
  <strong>Your review</strong>
  <div class="controls" style="margin:8px 0 0">
    <button id="mark-reviewed">mark reviewed</button>
    <button id="mark-flagged">flag for follow-up</button>
    <button id="mark-clear">clear</button>
    <span class="state" id="cur"></span>
  </div>
  <textarea id="note" placeholder="What did you check? What looked wrong? (saved in this browser)"></textarea>
</div>
<h2>Side by side</h2>
<div class="panes">{java_pane}{cpp_pane}</div>
<p class="sub" style="margin:14px 0 40px">Java is the source of truth. Ctrl+F searches both panes.</p>"""

    script = f"""
const slug = {json.dumps(pair.slug)};
const paths = {json.dumps([source.path for source in pair.cpp])};
let data = load(slug);
const note = document.getElementById('note');
const cur = document.getElementById('cur');
function paint() {{
  cur.className = 'state ' + (data.state || '');
  cur.textContent = data.state ? data.state + (data.at ? ' on ' + data.at.slice(0, 10) : '') : 'not reviewed';
}}
note.value = data.note || '';
paint();
for (const [id, value] of [['mark-reviewed', 'reviewed'], ['mark-flagged', 'flagged'], ['mark-clear', '']]) {{
  document.getElementById(id).addEventListener('click', () => {{
    data.state = value;
    data.at = value ? new Date().toISOString() : undefined;
    save(slug, data); paint();
  }});
}}
let timer = null;
note.addEventListener('input', () => {{
  clearTimeout(timer);
  timer = setTimeout(() => {{ data.note = note.value; save(slug, data); paint(); }}, 350);
}});
const tabs = Array.from(document.querySelectorAll('.tab'));
const panels = Array.from(document.querySelectorAll('.tabpanel'));
function showTab(index) {{
  tabs.forEach((t, i) => t.classList.toggle('on', i === index));
  panels.forEach((p, i) => {{ p.hidden = i !== index; }});
  const label = document.getElementById('cppPath');
  if (label) label.textContent = paths[index] || '';
}}
tabs.forEach((tab, index) => tab.addEventListener('click', () => showTab(index)));
for (const link of document.querySelectorAll('[data-goto]')) {{
  link.addEventListener('click', event => {{
    event.preventDefault();
    const [path, line] = link.dataset.goto.split(':');
    const index = paths.indexOf(path);
    if (index < 0) return;
    showTab(index);
    const target = document.getElementById('c' + index + '_L' + line);
    if (target) {{
      target.scrollIntoView({{block: 'center'}});
      target.nextElementSibling?.classList.add('hit');
    }}
  }});
}}"""
    return _page(f"{pair.java_class} - port review", depth, header, main, script)


def render_markdown(pairs: list[Pair], meta: dict) -> str:
    by_module: dict[str, list[Pair]] = {}
    for pair in pairs:
        by_module.setdefault(pair.module, []).append(pair)

    out = [
        "# Freerouting Java -> C++ port review worklist",
        "",
        f"Generated {meta['generated']} from {meta['commit']} on {meta['branch']}.",
        f"{len(pairs)} class pairs in {len(by_module)} modules, "
        f"{sum(1 for p in pairs if p.cpp)} with a C++ file.",
        "",
        "`j` and `c` are code lines with blank and comment-only lines dropped. `in file` is how many",
        "Java classes the port folded into one C++ file; when it is set, `size` compares the file",
        "against all of them together. `size` is C++ lines per Java line. `methods` is the share of",
        "Java method names that appear in the C++ in snake_case - pure name matching, so it says",
        "nothing about behaviour. Both are hints about where to look, not verdicts.",
        "",
        "## Modules",
        "",
        "| module | classes | with C++ | worth a look | port notes | Java lines | C++ lines | doc |",
        "|---|--:|--:|--:|--:|--:|--:|---|",
    ]
    for module in sorted(by_module, key=lambda m: (-len(by_module[m]), m)):
        group = by_module[module]
        doc = group[0].module_doc
        out.append("| {m} | {n} | {c} | {f} | {mk} | {j} | {cl} | {doc} |".format(
            m=module, n=len(group), c=sum(1 for p in group if p.cpp),
            f=sum(1 for p in group if p.review_flags()),
            mk=sum(len(p.markers) for p in group),
            j=sum(p.java_lines for p in group), cl=sum(p.cpp_lines for p in group),
            doc=f"`docs/migration/{doc}`" if doc else "-"))

    flagged = [p for p in pairs if p.review_flags()]
    flagged.sort(key=lambda p: (p.ratio if p.ratio is not None else 9, -len(p.markers)))
    out += ["", f"## Worth a look ({len(flagged)}), across all modules", "",
            "| class | module | package | status | j | c | in file | size | methods | why |",
            "|---|---|---|---|--:|--:|--:|--:|--:|---|"]
    for pair in flagged:
        out.append("| {cls} | {mod} | {pkg} | {status} | {j} | {c} | {shared} | {ratio} | {cov} | {why} |".format(
            cls=pair.java_class, mod=pair.module, pkg=pair.java_package or "(root)",
            status=pair.status, j=pair.java_lines, c=pair.cpp_lines,
            shared=(len(pair.shares_cpp_with) + 1) if pair.shares_cpp_with else "",
            ratio=_pct(pair.ratio), cov=_pct(pair.method_coverage),
            why="; ".join(pair.review_flags())))

    corrected = [p for p in pairs if p.overrode_class_map]
    if corrected:
        out += ["", f"## Pairings corrected against the class map ({len(corrected)})", "",
                "`JavaToCppClassMap.csv` matches simple class names only, so it can pair a Java class with",
                "a same-named class in another module. These are the ones where a header sitting in a",
                "directory matching the Java package was used instead - worth fixing in the CSV (task T002).",
                "", "| class | class map says | used instead |", "|---|---|---|"]
        for pair in corrected:
            out.append(f"| {pair.java_package}.{pair.java_class} | `{pair.overrode_class_map}` "
                       f"| `{pair.header}` |")

    out += ["", f"## Port notes found in the C++ ({sum(len(p.markers) for p in pairs)})", ""]
    for kind, _pattern, note in MARKER_PATTERNS:
        group = [(p, m) for p in pairs for m in p.markers if m.kind == kind]
        if not group:
            continue
        out += [f"### {kind} - {note} ({len(group)})", ""]
        for pair, marker in group:
            out.append(f"- `{marker.path}:{marker.line}` ({pair.module}/{pair.java_class}) - {marker.text}")
        out.append("")

    out += ["## Every pair, by module", ""]
    for module in sorted(by_module):
        group = by_module[module]
        out += [f"### {module} ({len(group)})", "",
                "| class | package | status | j | c | in file | size | methods | test |",
                "|---|---|---|--:|--:|--:|--:|--:|---|"]
        for pair in group:
            out.append("| {cls} | {pkg} | {status} | {j} | {c} | {shared} | {ratio} | {cov} | {test} |".format(
                cls=pair.java_class, pkg=pair.java_package or "(root)", status=pair.status,
                j=pair.java_lines, c=pair.cpp_lines,
                shared=(len(pair.shares_cpp_with) + 1) if pair.shares_cpp_with else "",
                ratio=_pct(pair.ratio), cov=_pct(pair.method_coverage),
                test="own" if pair.own_test else (f"{len(pair.neighbour_tests)} nearby"
                                                  if pair.neighbour_tests else "-")))
        out.append("")
    return "\n".join(out) + "\n"


def _clear_out_dir(out_dir: str, modules: set[str]) -> None:
    """Empty a previous run's output. ``-o`` is a user-supplied path, so refuse
    to delete anything that is not recognisably a site this script generated."""
    if not os.path.isdir(out_dir):
        return
    entries = set(os.listdir(out_dir))
    if not entries:
        return
    ours = {"index.html", "all.html", "worklist.html", "REVIEW.md", "pairs"} | modules
    if not entries <= ours:
        raise SystemExit(
            f"refusing to write into {out_dir}: it holds files this script did not generate "
            f"({', '.join(sorted(entries - ours))}). Point --out at a new or empty directory.")
    shutil.rmtree(out_dir)


def write_site(pairs: list[Pair], out_dir: str, meta: dict, formats: set[str]) -> dict:
    written = {"pages": 0, "bytes": 0}

    by_module: dict[str, list[Pair]] = {}
    for pair in pairs:
        by_module.setdefault(pair.module, []).append(pair)

    # Any module directory a previous run could have made, so a layout change
    # does not leave orphans behind and the guard still recognises its own work.
    from .model import MODULES
    known = {label if label != "(root)" else "_root" for label, _doc in MODULES.values()}
    _clear_out_dir(out_dir, known | {p.module_dir for p in pairs})
    os.makedirs(out_dir, exist_ok=True)

    def emit(rel: str, text: str) -> None:
        path = os.path.join(out_dir, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8") as handle:
            handle.write(text)
        written["pages"] += 1
        written["bytes"] += len(text.encode())

    if "html" in formats:
        emit("index.html", render_overview(pairs, meta))
        emit("all.html", render_listing(
            "All classes", f"{len(pairs)} pairs", pairs, meta, "",
            lambda p: p.module,
            '<p class="sub">Every pair, grouped by module. '
            '<a href="index.html">Back to the module overview.</a></p>'))

        flagged = [p for p in pairs if p.review_flags()]
        flagged.sort(key=lambda p: (p.ratio if p.ratio is not None else 9, -len(p.markers)))
        emit("worklist.html", render_listing(
            "Worth a look", f"{len(flagged)} of {len(pairs)} pairs", flagged, meta, "",
            lambda p: p.module,
            '<p class="sub">Thinnest ports first. These are hints about where to look, never a '
            'statement that the port is wrong. <a href="index.html">Back to the module overview.</a></p>'))

        for module, group in by_module.items():
            directory = group[0].module_dir
            doc = group[0].module_doc
            intro = (f'<p class="sub">Module doc: <code>docs/migration/{_esc(doc)}</code></p>'
                     if doc else "")
            emit(f"{directory}/index.html", render_listing(
                module, f"{len(group)} classes", group, meta, directory,
                lambda p: p.subpackage or "(module root)", intro))

        for position, pair in enumerate(pairs):
            siblings = by_module[pair.module]
            where = siblings.index(pair)
            emit(pair.out_path, render_pair(
                pair,
                siblings[where - 1] if where else None,
                siblings[where + 1] if where + 1 < len(siblings) else None,
                meta))

    if "md" in formats:
        emit("REVIEW.md", render_markdown(pairs, meta))

    return written


def build_meta(repo: str, pairs: list[Pair]) -> dict:
    def git(*args: str) -> str:
        import subprocess
        try:
            return subprocess.run(["git", "-C", repo, *args], capture_output=True, text=True,
                                  check=True).stdout.strip()
        except Exception:
            return "unknown"

    return {
        "generated": datetime.now(timezone.utc).strftime("%Y-%m-%d %H:%M UTC"),
        "commit": git("rev-parse", "--short", "HEAD"),
        "branch": git("rev-parse", "--abbrev-ref", "HEAD"),
        "pairs": len(pairs),
    }
