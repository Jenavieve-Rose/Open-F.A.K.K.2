#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Open-F.A.K.K.2 - chunk 3.2, error class "response tables" (design doc,
# section 5: 1,462 errors in fgame): Visual C++ 6 accepted a bare member
# function name as a pointer to member, standard C++ needs &Class::Method.
#
# Inside every CLASS_DECLARATION( Super, Class, id ) { ... }; table:
#   { &EV_Foo, Method }         ->  { &EV_Foo, &Class::Method }
#   { &EV_Foo, Base::Method }   ->  { &EV_Foo, &Base::Method }
# NULL responses and entries already in standard form are left alone.
import os
import re
import sys

sys.path.insert(0, os.path.dirname(__file__))
import portlib

root = portlib.tree()
TABLE = re.compile(r"(CLASS_DECLARATION\s*\(\s*\w+\s*,\s*(\w+)\s*,[^)]*\)\s*\{)(.*?)(\n\s*\}\s*;)", re.S)
ENTRY = re.compile(r"(\{\s*[^,{}]+?\s*,\s*)(\w+(?:::\w+)?)(\s*\})")


def fix(text):
    def table(m):
        cls = m.group(2)

        def entry(e):
            target = e.group(2)
            if target == "NULL":
                return e.group(0)
            qualified = target if "::" in target else f"{cls}::{target}"
            return e.group(1) + "&" + qualified + e.group(3)

        return m.group(1) + ENTRY.sub(entry, m.group(3)) + m.group(4)

    return TABLE.sub(table, text)


changed = [p for p in portlib.sources(root, (".c", ".cpp")) if portlib.rewrite(p, fix)]
portlib.report("03-response-tables", changed)
