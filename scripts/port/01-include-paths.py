#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Open-F.A.K.K.2 - chunk 3.2, error class "include paths":
#   - "../fgame/x.h" and "../qcommon/x.h" become "x.h": game/shared now holds
#     those headers and is on both modules' include path (cmake/Game.cmake)
#   - include names spelled in another case than the file on disk
#     (Entity.h, PlayerStart.h, Vector.h, BSpline.h) take the file's case, so
#     the code builds on case-sensitive file systems
#   - <malloc.h> (MSVC) becomes <stdlib.h>
import os
import re
import sys

sys.path.insert(0, os.path.dirname(__file__))
import portlib

root = portlib.tree()
on_disk = {}
for path in portlib.sources(root):
    on_disk.setdefault(os.path.basename(path).lower(), set()).add(os.path.basename(path))

INCLUDE = re.compile(r'(#\s*include\s*")([^"]+)(")')


def fix(text):
    def one(m):
        name = m.group(2)
        for prefix in ("../fgame/", "../qcommon/"):
            if name.startswith(prefix):
                name = name[len(prefix):]
        spellings = on_disk.get(name.lower())
        if spellings and name not in spellings and len(spellings) == 1:
            name = next(iter(spellings))
        return m.group(1) + name + m.group(3)

    text = INCLUDE.sub(one, text)
    return re.sub(r"#(\s*)include(\s*)<malloc\.h>", r"#\1include\2<stdlib.h>", text)


changed = [p for p in portlib.sources(root) if portlib.rewrite(p, fix)]
portlib.report("01-include-paths", changed)
