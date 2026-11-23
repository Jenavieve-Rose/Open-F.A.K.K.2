#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Open-F.A.K.K.2 - chunk 3.2, error class "C++ keywords as names": Visual
# C++ 6 let C++ code name local variables `or` (an alternative token for ||)
# and `bool`. Each such local is renamed through the block that declares it:
#   orientation_t or;   ->  orientation_t orient   (tagorient where the
#                           function already has an `orient`)
#   qboolean bool;      ->  qboolean flag
# Comments and string literals are left alone. A candidate name is skipped
# when the block or the function's parameter list already uses it.
import os
import re
import sys

sys.path.insert(0, os.path.dirname(__file__))
import portlib

root = portlib.tree()
RENAMES = {"or": ["orient", "tagorient"], "bool": ["flag", "boolvalue"]}
DECL = re.compile(r"^[ \t]*(?:orientation_t|qboolean)[ \t]+(or|bool)[ \t]*;", re.M)


def code_mask(text):
    """True for each character that is code (not a comment or literal)."""
    mask = [True] * len(text)
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith("//", i):
            j = text.find("\n", i)
            j = n if j < 0 else j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
        elif c in "\"'":
            j = i + 1
            while j < n and text[j] != c:
                j += 2 if text[j] == "\\" else 1
            j += 1
        else:
            i += 1
            continue
        for k in range(i, min(j, n)):
            mask[k] = False
        i = j
    return mask


def block_around(text, mask, pos):
    depth, start = 0, pos
    while start > 0:
        start -= 1
        if not mask[start]:
            continue
        if text[start] == "}":
            depth += 1
        elif text[start] == "{":
            if depth == 0:
                break
            depth -= 1
    depth, end = 0, start
    while end < len(text):
        if mask[end]:
            if text[end] == "{":
                depth += 1
            elif text[end] == "}":
                depth -= 1
                if depth == 0:
                    return start, end + 1
        end += 1
    raise RuntimeError("unbalanced braces")


def fix(text):
    while True:
        mask = code_mask(text)
        m = next((d for d in DECL.finditer(text) if mask[d.start(1)]), None)
        if not m:
            return text
        old = m.group(1)
        start, end = block_around(text, mask, m.start(1))
        block = text[start:end]
        # the block plus the function head before it (its parameter list)
        head = text[max(0, text.rfind(")", 0, start) - 400):start]
        new = next((c for c in RENAMES[old] if not re.search(r"\b%s\b" % c, head + block)), None)
        if new is None:
            raise RuntimeError(f"no free name for '{old}' near offset {start}")
        out, last = [], 0
        for w in re.finditer(r"\b%s\b" % old, block):
            if mask[start + w.start()]:
                out.append(block[last:w.start()] + new)
                last = w.end()
        out.append(block[last:])
        text = text[:start] + "".join(out) + text[end:]


changed = [p for p in portlib.sources(root, (".cpp",)) if portlib.rewrite(p, fix)]
portlib.report("05-keyword-identifiers", changed)
