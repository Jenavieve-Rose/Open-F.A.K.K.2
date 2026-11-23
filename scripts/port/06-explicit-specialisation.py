#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Open-F.A.K.K.2 - chunk 3.2, error class "explicit specialisation without
# template<>" (design doc, section 5): a member of a class template defined
# for one concrete argument, e.g.
#   inline void Container<str>::Archive( ... )
# needs "template<>" in standard C++. Definitions whose template argument is
# a template parameter name (Type, T) are generic and left alone.
import os
import re
import sys

sys.path.insert(0, os.path.dirname(__file__))
import portlib

root = portlib.tree()
DEF = re.compile(r"^(?P<indent>[ \t]*)(?P<head>(?:inline[ \t]+)?[A-Za-z_][\w<>*& \t]*?[ \t*&]+(?:Container|SafePtr)[ \t]*<[ \t]*(?P<arg>[\w \t*]+?)[ \t]*>[ \t]*::)", re.M)
GENERIC = {"Type", "T", "Class"}


def fix(text):
    def one(m):
        before = text[:m.start()].rstrip()
        if m.group("arg") in GENERIC or before.endswith(">") and "template" in before.splitlines()[-1]:
            return m.group(0)
        return m.group("indent") + "template<> " + m.group("head")

    return DEF.sub(one, text)


changed = [p for p in portlib.sources(root, (".cpp", ".h")) if portlib.rewrite(p, fix)]
portlib.report("06-explicit-specialisation", changed)
