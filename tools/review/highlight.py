"""A small, dependency-free syntax highlighter for Java and C++.

Highlighting happens here, in Python, rather than in the browser: the review
pages have to work offline from a ``file://`` URL, and pulling a highlighter
from a CDN would make them useless without a network.

One regex alternation does the whole scan, so a keyword inside a string or a
comment can never be re-tokenised.
"""

from __future__ import annotations

import html
import re

from .model import CPP_KEYWORDS, JAVA_KEYWORDS

_TOKEN = re.compile(
    r"""
    (?P<block>/\*.*?\*/)                   # /* ... */  (DOTALL)
  | (?P<line>//[^\n]*)                     # // ...
  | (?P<string>"(?:\\.|[^"\\\n])*")        # "..."
  | (?P<char>'(?:\\.|[^'\\\n])*')          # '...'
  | (?P<pre>^[ \t]*\#[ \t]*\w+)            # #include, #pragma
  | (?P<annot>@\w+)                        # @Override
  | (?P<number>\b(?:0[xX][0-9a-fA-F']+|\d[\d'.]*(?:[eE][-+]?\d+)?[fFuUlL]*)\b)
  | (?P<word>[A-Za-z_$][\w$]*)
    """,
    re.DOTALL | re.MULTILINE | re.VERBOSE,
)

_CLASS_OF = {
    "block": "c",
    "line": "c",
    "string": "s",
    "char": "s",
    "pre": "p",
    "annot": "a",
    "number": "n",
}


def highlight(text: str, language: str) -> str:
    keywords = JAVA_KEYWORDS if language == "java" else CPP_KEYWORDS
    out: list[str] = []
    position = 0
    for match in _TOKEN.finditer(text):
        if match.start() > position:
            out.append(html.escape(text[position : match.start()]))
        kind = match.lastgroup
        value = html.escape(match.group())
        if kind == "word":
            if match.group() in keywords:
                out.append(f'<span class="k">{value}</span>')
            elif match.group()[:1].isupper():
                out.append(f'<span class="t">{value}</span>')
            else:
                out.append(value)
        else:
            out.append(f'<span class="{_CLASS_OF[kind]}">{value}</span>')
        position = match.end()
    out.append(html.escape(text[position:]))
    return "".join(out)


def numbered(text: str, language: str, anchor_prefix: str) -> str:
    """A <pre> of highlighted, line-numbered source. Each line gets an id so a
    marker or a Java line reference can be linked to directly."""
    lines = highlight(text, language).split("\n")
    width = len(str(len(lines)))
    rows = []
    for number, line in enumerate(lines, start=1):
        rows.append(
            f'<span class="ln" id="{anchor_prefix}L{number}">'
            f'<a href="#{anchor_prefix}L{number}">{str(number).rjust(width)}</a></span>'
            f'<span class="lt">{line or " "}</span>'
        )
    return '<pre class="code">' + "\n".join(rows) + "</pre>"
