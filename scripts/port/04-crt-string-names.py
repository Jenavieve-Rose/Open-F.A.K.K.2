#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Open-F.A.K.K.2 - chunk 3.2, error class "Windows C runtime names"
# (design doc, section 5: 102 errors in fgame).
#
# stricmp, strcmpi, _stricmp -> Port_stricmp; strnicmp, _strnicmp ->
# Port_strnicmp. The Port_ functions (scripts/port/files/port_string.*,
# installed into shared/) keep the Microsoft runtime's lower-case folding,
# which the event system's sort order depends on; Q_stricmp folds to upper
# case (decision log, 23 Nov 2026). q_shared.h includes port_string.h.
import os
import re
import shutil
import sys

sys.path.insert(0, os.path.dirname(__file__))
import portlib

root = portlib.tree()
here = os.path.dirname(os.path.abspath(__file__))
for name in ("port_string.h", "port_string.c"):
    shutil.copyfile(os.path.join(here, "files", name), os.path.join(root, "shared", name))

CALLS = [
    (re.compile(r"(?<![\w.>])(?:_?stricmp|strcmpi)(\s*\()"), r"Port_stricmp\1"),
    (re.compile(r"(?<![\w.>])_?strnicmp(\s*\()"), r"Port_strnicmp\1"),
]


def fix(text):
    for pattern, repl in CALLS:
        text = pattern.sub(repl, text)
    return text


def include(text):
    if '#include "port_string.h"' in text:
        return text
    guard = "#define __Q_SHARED_H__\n"
    assert guard in text, "q_shared.h include guard not found"
    return text.replace(guard, guard + '\n#include "port_string.h"\n', 1)


changed = [p for p in portlib.sources(root) if not p.endswith("port_string.c") and portlib.rewrite(p, fix)]
if portlib.rewrite(os.path.join(root, "shared", "q_shared.h"), include):
    changed.append(os.path.join(root, "shared", "q_shared.h"))
portlib.report("04-crt-string-names", sorted(set(changed)))
