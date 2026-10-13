"""HTML and Markdown output for the Java -> C++ review site."""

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
    return "".join(
        f'<span class="chip {k}">{k} {counts[k]}</span>' for k in sorted(counts)
    )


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


def render_index(pairs: list[Pair], meta: dict) -> str:
    counts = {status: sum(1 for p in pairs if p.status == status) for status in STATUS_ORDER}
    flagged = [p for p in pairs if p.review_flags()]
    markers = sum(len(p.markers) for p in pairs)

    rows = []
    for pair in pairs:
        flags = pair.review_flags()
        rows.append(
            "<tr data-slug=\"{slug}\" data-status=\"{status}\" data-flagged=\"{fl}\" "
            "data-text=\"{text}\" data-ratio=\"{ratio}\" data-cov=\"{cov}\" "
            "data-java=\"{jl}\" data-cpp=\"{cl}\" data-shared=\"{shared}\" data-markers=\"{mk}\">"
            '<td><a href="pairs/{slug}.html">{cls}</a><div class="pkg">{pkg}</div></td>'
            '<td><span class="badge {status}">{status}</span></td>'
            '<td class="num">{jl}</td><td class="num">{cl}</td><td class="num">{shared}</td>'
            "<td>{ratio_bar}</td><td>{cov_bar}</td>"
            "<td>{chips}</td><td>{test}</td>"
            '<td>{flagtext}</td><td class="state" data-state-cell="1"></td></tr>'.format(
                slug=_esc(pair.slug),
                status=_esc(pair.status),
                fl="1" if flags else "0",
                text=_esc(f"{pair.java_package} {pair.java_class} {pair.cpp_class} "
                          + " ".join(f.path for f in pair.cpp)).lower(),
                ratio="" if pair.ratio is None else f"{pair.ratio:.4f}",
                cov="" if pair.method_coverage is None else f"{pair.method_coverage:.4f}",
                jl=pair.java_lines,
                cl=pair.cpp_lines,
                shared=(len(pair.shares_cpp_with) + 1) if pair.shares_cpp_with else "",
                mk=len(pair.markers),
                cls=_esc(pair.java_class),
                pkg=_esc(pair.java_package or "(root)"),
                ratio_bar=_bar(pair.ratio, 0.8, _size_title(pair)),
                cov_bar=_bar(pair.method_coverage),
                chips=_marker_chips(pair),
                test=('<span class="badge ported">own</span>' if pair.own_test
                      else ('<span class="badge">%d nearby</span>' % len(pair.neighbour_tests)
                            if pair.neighbour_tests else '<span class="sub">-</span>')),
                flagtext='<span class="flag">' + _esc("; ".join(flags)) + "</span>" if flags else "",
            )
        )

    status_buttons = "".join(
        f'<button data-status="{s}">{s} {counts[s]}</button>' for s in STATUS_ORDER if counts[s]
    )

    return f"""<!doctype html>
<html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Freerouting port review</title>
<style>{CSS}</style>
</head><body>
<header class="top"><div class="wrap">
  <h1>Freerouting Java &rarr; C++ port review</h1>
  <div class="sub">{_esc(meta['pairs'])} class pairs &middot; generated {_esc(meta['generated'])}
    &middot; {_esc(meta['commit'])} on {_esc(meta['branch'])}
    &middot; <a href="#" id="theme">toggle theme</a></div>
</div></header>
<main class="wrap">
  <div class="tiles">
    <div class="tile"><b>{len(pairs)}</b><span>pairs</span></div>
    <div class="tile"><b>{sum(1 for p in pairs if p.cpp)}</b><span>with C++</span></div>
    <div class="tile"><b>{counts['ported']}</b><span>ported</span></div>
    <div class="tile"><b>{counts['pending']}</b><span>pending</span></div>
    <div class="tile"><b>{len(flagged)}</b><span>worth a look</span></div>
    <div class="tile"><b>{markers}</b><span>port notes</span></div>
    <div class="tile"><b id="doneCount">0</b><span>you reviewed</span></div>
  </div>

  <div class="controls">
    <input type="search" id="q" placeholder="filter by class, package or path">
    {status_buttons}
    <button id="onlyFlagged">only worth a look</button>
    <button id="hideDone">hide reviewed</button>
    <button id="export">export my notes</button>
    <span class="sub" id="shown"></span>
  </div>

  <p class="sub">Click a column head to sort. <b>j/c</b> are code lines (blank and comment-only lines
  dropped). <b>in file</b> is how many Java classes
  the port folded into one C++ file; when it is set, <b>size</b> compares the file against all of them
  together, so it will not match c/j. <b>size</b> is C++ lines per Java line &mdash; a short bar means
  the port is much shorter than its Java original, which is a hint, not a verdict. <b>methods</b> is the share of Java method
  names that appear in the C++ in snake_case; it is pure name matching and says nothing about
  behaviour. Review marks are stored in this browser only.</p>

  <table id="t"><thead><tr>
    <th data-sort="text">class</th><th data-sort="status">status</th>
    <th data-sort="java" class="num">j</th><th data-sort="cpp" class="num">c</th>
    <th data-sort="shared" class="num">in file</th><th data-sort="ratio">size</th><th data-sort="cov">methods</th>
    <th data-sort="markers">port notes</th><th>test</th><th>worth a look</th><th>you</th>
  </tr></thead>
  <tbody>{''.join(rows)}</tbody></table>
  <p class="sub" style="margin:14px 0 40px">Generated by <code>tools/review_site.py</code>. Re-run it
  after every commit; your review marks survive because they are keyed by class name.</p>
</main>
<script>{REVIEW_JS}
const rows = Array.from(document.querySelectorAll('#t tbody tr'));
const state = {{ q: '', statuses: new Set(), onlyFlagged: false, hideDone: false, sort: null, dir: 1 }};
let saved = allSaved();

function paintStates() {{
  let done = 0;
  for (const row of rows) {{
    const entry = saved[row.dataset.slug] || {{}};
    const cell = row.querySelector('[data-state-cell]');
    cell.className = 'state ' + (entry.state || '');
    cell.textContent = entry.state === 'reviewed' ? 'reviewed'
                     : entry.state === 'flagged' ? 'flagged'
                     : (entry.note ? 'noted' : '');
    if (entry.state === 'reviewed') done++;
  }}
  document.getElementById('doneCount').textContent = done;
}}

function apply() {{
  let shown = 0;
  for (const row of rows) {{
    const entry = saved[row.dataset.slug] || {{}};
    let ok = true;
    if (state.q && !row.dataset.text.includes(state.q)) ok = false;
    if (ok && state.statuses.size && !state.statuses.has(row.dataset.status)) ok = false;
    if (ok && state.onlyFlagged && row.dataset.flagged !== '1') ok = false;
    if (ok && state.hideDone && entry.state === 'reviewed') ok = false;
    row.hidden = !ok;
    if (ok) shown++;
  }}
  document.getElementById('shown').textContent = shown + ' of ' + rows.length + ' shown';
}}

document.getElementById('q').addEventListener('input', e => {{
  state.q = e.target.value.trim().toLowerCase(); apply();
}});
for (const button of document.querySelectorAll('[data-status]')) {{
  button.addEventListener('click', () => {{
    const value = button.dataset.status;
    if (state.statuses.has(value)) state.statuses.delete(value); else state.statuses.add(value);
    button.classList.toggle('on'); apply();
  }});
}}
for (const [id, key] of [['onlyFlagged', 'onlyFlagged'], ['hideDone', 'hideDone']]) {{
  const button = document.getElementById(id);
  button.addEventListener('click', () => {{
    state[key] = !state[key]; button.classList.toggle('on'); apply();
  }});
}}
for (const head of document.querySelectorAll('th[data-sort]')) {{
  head.addEventListener('click', () => {{
    const key = head.dataset.sort;
    state.dir = state.sort === key ? -state.dir : 1;
    state.sort = key;
    const body = document.querySelector('#t tbody');
    const numeric = ['java', 'cpp', 'shared', 'ratio', 'cov', 'markers'].includes(key);
    rows.sort((a, b) => {{
      let x = a.dataset[key] ?? '', y = b.dataset[key] ?? '';
      if (numeric) {{
        x = x === '' ? -1 : parseFloat(x); y = y === '' ? -1 : parseFloat(y);
        return (x - y) * state.dir;
      }}
      return String(x).localeCompare(String(y)) * state.dir;
    }});
    for (const row of rows) body.appendChild(row);
  }});
}}
document.getElementById('export').addEventListener('click', () => {{
  saved = allSaved();
  const lines = ['# Port review notes', '', 'Generated ' + new Date().toISOString(), ''];
  for (const group of ['flagged', 'reviewed', '']) {{
    const picked = rows.filter(r => {{
      const e = saved[r.dataset.slug] || {{}};
      return group ? e.state === group : (!e.state && e.note);
    }});
    if (!picked.length) continue;
    lines.push('## ' + (group || 'noted only') + ' (' + picked.length + ')', '');
    for (const row of picked) {{
      const entry = saved[row.dataset.slug];
      lines.push('- **' + row.dataset.slug + '**' + (entry.note ? ' - ' + entry.note.replace(/\\n/g, ' ') : ''));
    }}
    lines.push('');
  }}
  download('port-review-notes.md', lines.join('\\n'));
}});
document.getElementById('theme').addEventListener('click', e => {{
  e.preventDefault();
  const root = document.documentElement;
  const now = root.getAttribute('data-theme');
  root.setAttribute('data-theme', now === 'dark' ? 'light' : 'dark');
}});
window.addEventListener('focus', () => {{ saved = allSaved(); paintStates(); apply(); }});
paintStates(); apply();
</script>
</body></html>
"""


def render_pair(pair: Pair, previous: Pair | None, nxt: Pair | None, meta: dict) -> str:
    java_pane = (
        f'<div class="pane"><header><span class="path">{_esc(pair.java.path)}</span>'
        f'<span class="sub">{pair.java.code_lines} code lines</span></header>'
        f'<div class="scroll">{numbered(pair.java.text, "java", "j")}</div></div>'
        if pair.java
        else '<div class="pane"><header>no Java file</header></div>'
    )

    tabs, panels = [], []
    for index, source in enumerate(pair.cpp):
        active = " on" if index == 0 else ""
        label = {"header": "header", "impl": ".cpp", "test": "test"}.get(source.role, source.role)
        tabs.append(
            f'<button class="tab{active}" data-tab="{index}">{label}'
            f' <span class="sub">{source.code_lines}</span></button>'
        )
        panels.append(
            f'<div class="tabpanel" data-panel="{index}"{"" if index == 0 else " hidden"}>'
            f'<div class="scroll">{numbered(source.text, "cpp", f"c{index}_")}</div></div>'
        )
    cpp_pane = (
        '<div class="pane"><div class="tabs">' + "".join(tabs) + "</div>"
        + '<header><span class="path" id="cppPath">'
        + _esc(pair.cpp[0].path) + "</span></header>" + "".join(panels) + "</div>"
        if pair.cpp
        else '<div class="pane"><header>no C++ file found</header>'
             '<div style="padding:12px" class="sub">The class map has no C++ header for this class, and no '
             'header under <code>src/</code> carries its name. That is expected for a Java helper whose logic '
             'was folded into another C++ class &mdash; check the reason column and the module doc before '
             'calling it a gap.</div></div>'
    )

    marker_items = "".join(
        f'<li><span class="chip {m.kind}">{m.kind}</span> '
        f'<a href="#" data-goto="{_esc(m.path)}:{m.line}">{_esc(m.path)}:{m.line}</a><br>'
        f"<code>{_esc(m.text)}</code></li>"
        for m in pair.markers
    )

    missing = ""
    if pair.missing_methods:
        shown = ", ".join(_esc(name) for name in pair.missing_methods[:40])
        more = f" and {len(pair.missing_methods) - 40} more" if len(pair.missing_methods) > 40 else ""
        missing = (
            f'<h2>Java methods with no same-named C++ function ({len(pair.missing_methods)} '
            f'of {pair.total_methods})</h2><p class="sub">Name matching only. A method can be renamed, '
            f'inlined, folded into a neighbour class or legitimately dropped &mdash; this list is a place to '
            f'start looking, not a defect list.</p><p><code>{shown}{more}</code></p>'
        )

    notes = "".join(f"<li>{_esc(note)}</li>" for note in pair.notes)
    if pair.shares_cpp_with:
        notes += ('<li>This C++ file also hosts: '
                  + _esc(", ".join(pair.shares_cpp_with))
                  + '. The size bar compares the file against all of them together.</li>')
    if pair.neighbour_tests:
        links = ", ".join(f"<code>{_esc(t)}</code>" for t in pair.neighbour_tests[:12])
        notes += f"<li>Tests that include this header but are named for another class: {links}</li>"

    flags = pair.review_flags()
    flag_html = (
        '<h2>Worth a look</h2><ul class="notes">'
        + "".join(f'<li class="flag">{_esc(f)}</li>' for f in flags)
        + "</ul>"
        if flags
        else ""
    )

    nav = []
    if previous:
        nav.append(f'<a href="{_esc(previous.slug)}.html">&larr; {_esc(previous.java_class)}</a>')
    nav.append('<a href="../index.html">index</a>')
    if nxt:
        nav.append(f'<a href="{_esc(nxt.slug)}.html">{_esc(nxt.java_class)} &rarr;</a>')

    return f"""<!doctype html>
<html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>{_esc(pair.java_class)} - port review</title>
<style>{CSS}</style>
</head><body>
<header class="top"><div class="wrap">
  <h1>{_esc(pair.java_class)} <span class="badge {_esc(pair.status)}">{_esc(pair.status)}</span></h1>
  <div class="nav">{" &middot; ".join(nav)}</div>
</div></header>
<main class="wrap">
  <div class="meta">
    <span>package <b>{_esc(pair.java_package or "(root)")}</b></span>
    <span>Java <b>{pair.java_lines}</b> lines</span>
    <span>C++ <b>{pair.cpp_lines}</b> lines</span>
    <span>size <b>{_pct(pair.ratio)}</b></span>
    <span>method names found <b>{_pct(pair.method_coverage)}</b></span>
    <span>C++ side <b>{_esc(pair.resolution)}</b></span>
    {f"<span>size compares <b>{len(pair.shares_cpp_with) + 1} Java classes</b> against this one file</span>" if pair.shares_cpp_with else ""}
    {f"<span>class map reason <b>{_esc(pair.reason)}</b></span>" if pair.reason else ""}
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
  <p class="sub" style="margin:14px 0 40px">Java is the source of truth. Ctrl+F searches both panes.</p>
</main>
<script>{REVIEW_JS}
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
    if (target) target.scrollIntoView({{block: 'center'}});
    if (target) target.nextElementSibling?.classList.add('hit');
  }});
}}
</script>
</body></html>
"""


def render_markdown(pairs: list[Pair], meta: dict) -> str:
    flagged = [p for p in pairs if p.review_flags()]
    flagged.sort(key=lambda p: (p.ratio if p.ratio is not None else 9, -len(p.markers)))
    with_markers = [p for p in pairs if p.markers]

    out = [
        "# Freerouting Java -> C++ port review worklist",
        "",
        f"Generated {meta['generated']} from {meta['commit']} on {meta['branch']}.",
        f"{len(pairs)} class pairs, {sum(1 for p in pairs if p.cpp)} with a C++ file.",
        "",
        "`j` and `c` are code lines with blank and comment-only lines dropped. `size` is C++ lines",
        "per Java line. `methods` is the share of Java method names that appear in the C++ in",
        "snake_case - pure name matching, so it says nothing about behaviour. Both are hints about",
        "where to look, not verdicts.",
        "",
        f"## Worth a look ({len(flagged)})",
        "",
        "| class | package | status | j | c | in file | size | methods | notes | why |",
        "|---|---|---|--:|--:|--:|--:|--:|--:|---|",
    ]
    for pair in flagged:
        out.append(
            "| {cls} | {pkg} | {status} | {j} | {c} | {shared} | {ratio} | {cov} | {mk} | {why} |".format(
                cls=pair.java_class,
                pkg=pair.java_package or "(root)",
                status=pair.status,
                j=pair.java_lines,
                c=pair.cpp_lines,
                shared=(len(pair.shares_cpp_with) + 1) if pair.shares_cpp_with else "",
                ratio=_pct(pair.ratio),
                cov=_pct(pair.method_coverage),
                mk=len(pair.markers),
                why="; ".join(pair.review_flags()),
            )
        )

    corrected = [p for p in pairs if p.overrode_class_map]
    if corrected:
        out += ["", f"## Pairings corrected against the class map ({len(corrected)})", "",
                "`JavaToCppClassMap.csv` matches simple class names only, so it can pair a Java class with",
                "a same-named class in another module. These are the ones where a header sitting in a",
                "directory matching the Java package was used instead - worth fixing in the CSV (task T002).",
                "", "| class | class map says | used instead |", "|---|---|---|"]
        for pair in corrected:
            out.append(f"| {pair.java_package}.{pair.java_class} | `{pair.overrode_class_map}` | `{pair.header}` |")

    out += ["", f"## Port notes found in the C++ ({sum(len(p.markers) for p in pairs)})", ""]
    for kind, _pattern, note in MARKER_PATTERNS:
        group = [(p, m) for p in with_markers for m in p.markers if m.kind == kind]
        if not group:
            continue
        out += [f"### {kind} - {note} ({len(group)})", ""]
        for pair, marker in group:
            out.append(f"- `{marker.path}:{marker.line}` ({pair.java_class}) - {marker.text}")
        out.append("")

    out += ["## Every pair", "",
            "| class | package | status | j | c | in file | size | methods | test |",
            "|---|---|---|--:|--:|--:|--:|--:|---|"]
    for pair in pairs:
        out.append(
            "| {cls} | {pkg} | {status} | {j} | {c} | {shared} | {ratio} | {cov} | {test} |".format(
                cls=pair.java_class,
                pkg=pair.java_package or "(root)",
                status=pair.status,
                j=pair.java_lines,
                c=pair.cpp_lines,
                shared=(len(pair.shares_cpp_with) + 1) if pair.shares_cpp_with else "",
                ratio=_pct(pair.ratio),
                cov=_pct(pair.method_coverage),
                test="own" if pair.own_test else (f"{len(pair.neighbour_tests)} nearby"
                                                  if pair.neighbour_tests else "-"),
            )
        )
    return "\n".join(out) + "\n"


def _clear_out_dir(out_dir: str) -> None:
    """Empty a previous run's output. ``-o`` is a user-supplied path, so refuse
    to delete anything that is not recognisably a site this script generated."""
    if not os.path.isdir(out_dir):
        return
    entries = set(os.listdir(out_dir))
    if not entries:
        return
    ours = {"index.html", "pairs", "REVIEW.md"}
    if not entries <= ours:
        raise SystemExit(
            f"refusing to write into {out_dir}: it holds files this script did not generate "
            f"({', '.join(sorted(entries - ours))}). Point --out at a new or empty directory."
        )
    shutil.rmtree(out_dir)


def write_site(pairs: list[Pair], out_dir: str, meta: dict, formats: set[str]) -> dict:
    written = {"pages": 0, "bytes": 0}
    _clear_out_dir(out_dir)
    os.makedirs(os.path.join(out_dir, "pairs"), exist_ok=True)

    if "html" in formats:
        index = render_index(pairs, meta)
        path = os.path.join(out_dir, "index.html")
        with open(path, "w", encoding="utf-8") as handle:
            handle.write(index)
        written["pages"] += 1
        written["bytes"] += len(index.encode())

        for position, pair in enumerate(pairs):
            previous = pairs[position - 1] if position else None
            nxt = pairs[position + 1] if position + 1 < len(pairs) else None
            page = render_pair(pair, previous, nxt, meta)
            with open(os.path.join(out_dir, "pairs", pair.slug + ".html"), "w", encoding="utf-8") as handle:
                handle.write(page)
            written["pages"] += 1
            written["bytes"] += len(page.encode())

    if "md" in formats:
        text = render_markdown(pairs, meta)
        with open(os.path.join(out_dir, "REVIEW.md"), "w", encoding="utf-8") as handle:
            handle.write(text)
        written["pages"] += 1
        written["bytes"] += len(text.encode())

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
